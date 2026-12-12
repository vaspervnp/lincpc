// csdec.cpp - decimal for C# programs on LinCPC (part of the runtime, csrt.cpp)
//
// A decimal is what .NET makes it: a whole number of 96 bits, a scale from 0 to
// 28 that says how many of its digits stand behind the point, and a sign.
// 1.10m is 110 with scale 2, and stays that: it prints as 1.10. Arithmetic is
// exact where the result fits; where it does not, digits come off the end,
// rounded half to even, as in .NET.
//
// The 96 bits are worked on as words of 16 bits, the lowest first, because a
// product of two such words fits the 32 bits the C++ compiler can multiply.
// A division by a number of up to 16 bits is quick; by a larger one it is done
// bit by bit and takes a good part of a second.

struct cs_M { unsigned long lo; unsigned long mid; unsigned long hi; unsigned long sf; };
// sf: the scale in its low byte; its top bit: the number is negative
#define CS_MNEG 0x80000000

//@ cs_mmov:
#ifdef CS_cs_mmov
cs_M *cs_mmov(cs_M *d, cs_M *s)         // d = s
{
    memcpy((char *)d, (char *)s, 16);
    return d;
}
#endif

//@ cs_e16: cs_range
#ifdef CS_cs_e16
char *cs_e16(char *a, long i)           // an element of a decimal[]
{
    if (!a || i < 0 || i >= (long)((unsigned *)a)[-1])
        cs_range(a);
    return a + ((unsigned)i << 4);
}
#endif

//@ cs_mcore: X_OVERFLOW
#ifdef CS_cs_mcore
void cs_mover()
{
    cs_err(CS_K_OVERFLOW, "Overflow", "Value was either too large or too small for a Decimal.");
}

void cs_wload(unsigned *w, cs_M *m, char n)     // the 96 bits of m as w[0..5], zeroes above up to n words
{
    char i;
    memcpy((char *)w, (char *)m, 12);
    for (i = 6; i < n; i++)
        w[i] = 0;
}

char cs_wzero(unsigned *w, char n)      // are these n words all 0?
{
    while (n > 0) {
        n--;
        if (w[n])
            return 0;
    }
    return 1;
}

unsigned cs_wmul(unsigned *w, char n, unsigned by)      // w *= by; what does not fit comes back
{
    unsigned long t, carry = 0;
    char i;
    for (i = 0; i < n; i++) {
        t = (unsigned long)w[i] * by + carry;
        w[i] = (unsigned)t;
        carry = t >> 16;
    }
    return (unsigned)carry;
}

unsigned cs_wdiv(unsigned *w, char n, unsigned by)      // w /= by; the remainder comes back
{
    unsigned long t, rem = 0;
    while (n > 0) {
        n--;
        t = (rem << 16) | w[n];
        w[n] = (unsigned)(t / by);
        rem = t - (unsigned long)w[n] * by;
    }
    return (unsigned)rem;
}

char cs_wadd(unsigned *a, unsigned *b, char n)  // a += b; 1 if that did not fit
{
    unsigned long t = 0;
    char i;
    for (i = 0; i < n; i++) {
        t += (unsigned long)a[i] + b[i];
        a[i] = (unsigned)t;
        t >>= 16;
    }
    return (char)t;
}

char cs_wsub(unsigned *a, unsigned *b, char n)  // a -= b; 1 if b was the larger
{
    unsigned long t;
    char borrow = 0, i;
    for (i = 0; i < n; i++) {
        t = (unsigned long)a[i] - b[i] - borrow;
        a[i] = (unsigned)t;
        borrow = (t >> 16) ? 1 : 0;
    }
    return borrow;
}

int cs_wcmp(unsigned *a, unsigned *b, char n)   // -1, 0, 1
{
    while (n > 0) {
        n--;
        if (a[n] != b[n])
            return a[n] < b[n] ? -1 : 1;
    }
    return 0;
}

void cs_winc(unsigned *w, char n)       // w += 1
{
    char i = 0;
    while (i < n && ++w[i] == 0)
        i++;
}

void cs_waddu(unsigned *w, char n, unsigned v)  // w += v
{
    char i = 1;
    w[0] += v;
    if (w[0] < v)
        while (i < n && ++w[i] == 0)
            i++;
}

void cs_wpow10(unsigned *w, char n, int k)      // w *= 10^k
{
    while (k >= 4) {
        cs_wmul(w, n, 10000);
        k -= 4;
    }
    while (k > 0) {
        cs_wmul(w, n, 10);
        k--;
    }
}

// Make the n words of w fit 96 bits, and the scale 28: digits come off the end, the number rounded
// half to even. 0: it does not fit even without digits behind the point.
char cs_wfit(unsigned *w, char n, int *scale)
{
    unsigned last = 0;
    char sticky = 0, cut = 0;
    while (*scale > 28 || !cs_wzero(w + 6, n - 6)) {
        if (*scale <= 0)
            return 0;
        if (last)
            sticky = 1;
        last = cs_wdiv(w, n, 10);
        (*scale)--;
        cut = 1;
    }
    if (cut && (last > 5 || (last == 5 && (sticky || (w[0] & 1))))) {
        cs_winc(w, n);
        if (!cs_wzero(w + 6, n - 6))
            return cs_wfit(w, n, scale);
    }
    return 1;
}

cs_M *cs_mmake(cs_M *out, unsigned *w, int scale, char neg)     // the decimal that is w, scale, sign
{
    memcpy((char *)out, (char *)w, 12);
    out->sf = (unsigned long)scale;
    if (neg && !cs_wzero(w, 6))
        out->sf |= CS_MNEG;
    return out;
}

// a and b with the same scale (the larger of the two), as numbers of 12 words -> that scale
int cs_malign(cs_M *a, cs_M *b, unsigned *x, unsigned *y)
{
    int sa = (int)(a->sf & 255), sb = (int)(b->sf & 255);
    cs_wload(x, a, 12);
    cs_wload(y, b, 12);
    if (sa < sb) {
        cs_wpow10(x, 12, sb - sa);
        return sb;
    }
    cs_wpow10(y, 12, sa - sb);
    return sa;
}
#endif

//@ cs_madd: cs_mcore
#ifdef CS_cs_madd
cs_M *cs_madd(cs_M *out, cs_M *a, cs_M *b, char sub)    // out = a + b, or a - b
{
    unsigned x[12], y[12];
    int scale = cs_malign(a, b, x, y);
    char na = (a->sf & CS_MNEG) != 0, nb = ((b->sf & CS_MNEG) != 0) != (sub != 0), neg = na;
    if (na == nb)
        cs_wadd(x, y, 12);
    else if (cs_wcmp(x, y, 12) >= 0)
        cs_wsub(x, y, 12);
    else {
        cs_wsub(y, x, 12);
        memcpy((char *)x, (char *)y, 24);
        neg = nb;
    }
    if (!cs_wfit(x, 12, &scale))
        cs_mover();
    return cs_mmake(out, x, scale, neg);
}
#endif

//@ cs_mmul: cs_mcore
#ifdef CS_cs_mmul
cs_M *cs_mmul(cs_M *out, cs_M *a, cs_M *b)      // out = a * b
{
    unsigned x[6], y[6], p[12];
    unsigned long t, carry;
    char i, j;
    int scale = (int)(a->sf & 255) + (int)(b->sf & 255);
    cs_wload(x, a, 6);
    cs_wload(y, b, 6);
    for (i = 0; i < 12; i++)
        p[i] = 0;
    for (i = 0; i < 6; i++) {
        if (!x[i])
            continue;
        carry = 0;
        for (j = 0; j < 6; j++) {
            t = (unsigned long)x[i] * y[j] + p[i + j] + carry;
            p[i + j] = (unsigned)t;
            carry = t >> 16;
        }
        p[i + 6] = (unsigned)carry;
    }
    if (!cs_wfit(p, 12, &scale))
        cs_mover();
    return cs_mmake(out, p, scale, ((a->sf ^ b->sf) & CS_MNEG) != 0);
}
#endif

//@ cs_mdiv: cs_mcore X_ZERO
#ifdef CS_cs_mdiv
// q = x / d and x = the remainder: numbers of n words, d not 0. Bit by bit, from the highest bit of x down.
void cs_wdivmod(unsigned *x, unsigned *d, unsigned *q, char n)
{
    unsigned r[13];
    int bit;
    char i;
    for (i = 0; i < n; i++)
        q[i] = r[i] = 0;
    bit = n * 16;
    while (bit > 0 && !x[(bit - 1) >> 4])
        bit -= 16;
    while (bit > 0) {
        bit--;
        for (i = n; i > 1; ) {          // r = r * 2 + the next bit of x
            i--;
            r[i] = (r[i] << 1) | (r[i - 1] >> 15);
        }
        r[0] = (r[0] << 1) | ((x[bit >> 4] >> (bit & 15)) & 1);
        if (cs_wcmp(r, d, n) >= 0) {
            cs_wsub(r, d, n);
            q[bit >> 4] |= 1 << (bit & 15);
        }
    }
    memcpy((char *)x, (char *)r, n * 2);
}

cs_M *cs_mdiv(cs_M *out, cs_M *a, cs_M *b, char rem)    // out = a / b, or a % b
{
    unsigned x[13], y[13], q[13];
    unsigned long t;
    unsigned d, r, digit;
    int scale, sa = (int)(a->sf & 255), sb = (int)(b->sf & 255);
    char neg = ((a->sf ^ b->sf) & CS_MNEG) != 0;
    cs_wload(y, b, 13);
    if (cs_wzero(y, 6))
        cs_err(CS_K_ZERO, "DivideByZero", "Attempted to divide by zero.");
    if (rem) {                          // what is left of a after whole steps of b: both with one scale
        scale = cs_malign(a, b, x, y);
        x[12] = y[12] = 0;
        cs_wdivmod(x, y, q, 12);
        return cs_mmake(out, x, scale, (a->sf & CS_MNEG) != 0);
    }
    cs_wload(x, a, 13);
    scale = sa - sb;
    if (cs_wzero(y + 1, 5)) {           // a divisor of 16 bits: word by word
        d = y[0];
        memcpy((char *)q, (char *)x, 14);
        r = cs_wdiv(q, 7, d);
        // digits behind the point, as long as something is left and there is room for them
        while (r && scale < 28 && q[5] < 6553 && !q[6]) {
            t = (unsigned long)r * 10;
            digit = (unsigned)(t / d);
            r = (unsigned)(t - (unsigned long)digit * d);
            cs_wmul(q, 7, 10);
            cs_waddu(q, 7, digit);
            scale++;
        }
        if ((unsigned long)r * 2 > d || ((unsigned long)r * 2 == d && (q[0] & 1)))
            cs_winc(q, 7);
    } else {
        cs_wdivmod(x, y, q, 7);         // x is the remainder now
        while (!cs_wzero(x, 7) && scale < 28 && q[5] < 6553 && !q[6]) {
            cs_wmul(x, 7, 10);
            digit = 0;
            while (cs_wcmp(x, y, 7) >= 0) {
                cs_wsub(x, y, 7);
                digit++;
            }
            cs_wmul(q, 7, 10);
            cs_waddu(q, 7, digit);
            scale++;
        }
        cs_wadd(x, x, 7);               // half of the divisor or more left: round, half to even
        digit = cs_wcmp(x, y, 7);
        if ((int)digit > 0 || (digit == 0 && (q[0] & 1)))
            cs_winc(q, 7);
    }
    for (d = 7; d < 12; d++)
        q[d] = 0;
    if (scale < 0) {                    // 10 / 0.001: no digits behind the point to take the scale from
        cs_wpow10(q, 12, -scale);
        scale = 0;
    }
    if (!cs_wfit(q, 12, &scale))
        cs_mover();
    return cs_mmake(out, q, scale, neg);
}
#endif

//@ cs_mneg:
#ifdef CS_cs_mneg
cs_M *cs_mneg(cs_M *out, cs_M *a)       // out = -a
{
    memcpy((char *)out, (char *)a, 16);
    if (a->lo || a->mid || a->hi)
        out->sf ^= CS_MNEG;
    return out;
}
#endif

//@ cs_mabs:
#ifdef CS_cs_mabs
cs_M *cs_mabs(cs_M *out, cs_M *a)
{
    memcpy((char *)out, (char *)a, 16);
    out->sf &= 255;
    return out;
}
#endif

//@ cs_mcmp: cs_mcore
#ifdef CS_cs_mcmp
int cs_mcmp(cs_M *a, cs_M *b)           // -1, 0, 1
{
    unsigned x[12], y[12];
    char na = (a->sf & CS_MNEG) != 0, nb = (b->sf & CS_MNEG) != 0;
    int c;
    cs_malign(a, b, x, y);
    if (cs_wzero(x, 12) && cs_wzero(y, 12))
        return 0;
    if (na != nb)
        return na ? -1 : 1;
    c = cs_wcmp(x, y, 12);
    return na ? -c : c;
}
#endif

//@ cs_mfi:
#ifdef CS_cs_mfi
cs_M *cs_mfi(cs_M *out, long v)         // an int as a decimal
{
    out->mid = out->hi = out->sf = 0;
    if (v < 0) {
        out->sf = CS_MNEG;
        v = -v;
    }
    out->lo = (unsigned long)v;
    return out;
}
#endif

//@ cs_mfu:
#ifdef CS_cs_mfu
cs_M *cs_mfu(cs_M *out, unsigned long v)        // a uint as a decimal
{
    out->lo = v;
    out->mid = out->hi = out->sf = 0;
    return out;
}
#endif

//@ cs_mfq:
#ifdef CS_cs_mfq
cs_M *cs_mfq(cs_M *out, cs_Q *v, char sign)     // a long (sign) or a ulong as a decimal
{
    unsigned long lo = v->lo, hi = v->hi;
    out->hi = out->sf = 0;
    if (sign && (hi & 0x80000000)) {
        out->sf = CS_MNEG;
        lo = ~lo + 1;
        hi = ~hi + (lo == 0);
    }
    out->lo = lo;
    out->mid = hi;
    return out;
}
#endif

//@ cs_mround: cs_mcore
#ifdef CS_cs_mround
// out = a with at most `places` digits behind the point. how: 0 to the nearest, a half to the even
// one (Math.Round); 1 a half away from zero (as ToString("F2") does it); 2 down (Floor); 3 up (Ceiling);
// 4 towards zero (Truncate)
cs_M *cs_mround(cs_M *out, cs_M *a, int places, char how)
{
    unsigned w[7];
    unsigned last = 0;
    char sticky = 0, neg = (a->sf & CS_MNEG) != 0, up = 0;
    int scale = (int)(a->sf & 255);
    cs_wload(w, a, 7);
    if (scale <= places)
        return cs_mmov(out, a);
    while (scale > places) {
        if (last)
            sticky = 1;
        last = cs_wdiv(w, 6, 10);
        scale--;
    }
    if (how == 0)
        up = last > 5 || (last == 5 && (sticky || (w[0] & 1)));
    else if (how == 1)
        up = last >= 5;
    else if (how == 2)
        up = neg && (last || sticky);
    else if (how == 3)
        up = !neg && (last || sticky);
    if (up)
        cs_winc(w, 7);
    if (w[6])
        cs_mover();
    return cs_mmake(out, w, scale, neg);
}
#endif

//@ cs_mscale: cs_mround
#ifdef CS_cs_mscale
cs_M *cs_mscale(cs_M *out, cs_M *a, int places) // exactly `places` digits behind the point, for {x:F2}
{
    unsigned w[12];
    int scale;
    cs_mround(out, a, places, 1);
    scale = (int)(out->sf & 255);
    if (scale < places) {
        cs_wload(w, out, 12);
        cs_wpow10(w, 12, places - scale);
        if (cs_wzero(w + 6, 6)) {       // (if the zeroes do not fit, it stays as it is)
            memcpy((char *)out, (char *)w, 12);
            out->sf = (out->sf & CS_MNEG) | (unsigned long)places;
        }
    }
    return out;
}
#endif

//@ cs_mtq: cs_mcore
#ifdef CS_cs_mtq
// The whole part of a decimal as a long (how 0), a ulong (1), an int (2), a uint (3): what does not fit is
// an OverflowException, as in .NET.
cs_Q *cs_mtq(cs_Q *out, cs_M *a, char how)
{
    unsigned w[6];
    int scale = (int)(a->sf & 255);
    char neg = (a->sf & CS_MNEG) != 0, bad;
    unsigned long lo, hi;
    cs_wload(w, a, 6);
    while (scale > 0) {
        cs_wdiv(w, 6, 10);
        scale--;
    }
    lo = (unsigned long)w[0] | ((unsigned long)w[1] << 16);
    hi = (unsigned long)w[2] | ((unsigned long)w[3] << 16);
    neg = neg && (lo || hi || w[4] || w[5]);
    bad = w[4] || w[5];
    if (how == 0)
        bad = bad || (neg ? (hi > 0x80000000 || (hi == 0x80000000 && lo)) : hi >= 0x80000000);
    else if (how == 1)
        bad = bad || neg;
    else if (how == 2)
        bad = bad || hi || (neg ? lo > 0x80000000 : lo >= 0x80000000);
    else
        bad = bad || hi || neg;
    if (bad)
        cs_err(CS_K_OVERFLOW, "Overflow", how == 2 ? "Value was either too large or too small for an Int32."
               : how == 3 ? "Value was either too large or too small for a UInt32."
               : how == 0 ? "Value was either too large or too small for an Int64."
               : "Value was either too large or too small for a UInt64.");
    if (neg) {
        lo = ~lo + 1;
        hi = ~hi + (lo == 0);
    }
    out->lo = lo;
    out->hi = hi;
    return out;
}
#endif

//@ cs_mtos: cs_mcore
#ifdef CS_cs_mtos
char *cs_mtos(cs_M *a)                  // ToString() of a decimal: all its digits, the zeroes at its end too
{
    unsigned w[6];
    char t[36];
    int scale = (int)(a->sf & 255), n = 0, i;
    unsigned r;
    char k, neg, *s, *p;
    cs_wload(w, a, 6);
    neg = (a->sf & CS_MNEG) && !cs_wzero(w, 6);
    while (!cs_wzero(w, 6)) {           // the digits, the lowest first, four at a time
        r = cs_wdiv(w, 6, 10000);
        for (k = 0; k < 4; k++) {
            t[n++] = '0' + r % 10;
            r /= 10;
        }
    }
    while (n > 0 && t[n - 1] == '0')
        n--;
    while (n <= scale)                  // 0.05: zeroes up to the one in front of the point
        t[n++] = '0';
    s = cs_newstr(n + (scale ? 1 : 0) + neg);
    p = s;
    if (neg)
        *p++ = '-';
    for (i = n - 1; i >= 0; i--) {
        *p++ = t[i];
        if (i == scale && scale)
            *p++ = '.';
    }
    return s;
}
#endif

//@ cs_mparse: cs_mcore
#ifdef CS_cs_mparse
// The text as a decimal: blanks, a sign, digits (commas between them are passed over), a point, digits,
// E and an exponent (limit: what a double's text may have), blanks. digits: how many digits count, the
// rest rounds (29: all that fit). 0: it is no number, or too large.
char cs_mtext(char *s, cs_M *out, char most)
{
    unsigned w[7], v[7];
    int scale = 0, ex = 0, kept = 0, e = 0;
    char neg = 0, any = 0, point = 0, drop = 0, sticky = 0, eneg = 0, c;
    unsigned n, i = 0, last = 0;
    if (!s)
        return 0;
    n = ((unsigned *)s)[-1];
    while (i < n && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    if (i < n && (s[i] == '-' || s[i] == '+'))
        neg = s[i++] == '-';
    for (c = 0; c < 7; c++)
        w[c] = 0;
    for (; i < n; i++) {
        c = s[i];
        if (c == '.' && !point) {
            point = 1;
            continue;
        }
        if (c == ',' && !point && any)
            continue;
        if (c < '0' || c > '9')
            break;
        any = 1;
        if (!drop) {
            memcpy((char *)v, (char *)w, 14);
            cs_wmul(v, 7, 10);
            cs_waddu(v, 7, (unsigned)(c - '0'));
            if (v[6] || (kept >= most && (kept || c != '0')) || (point && scale == 28))
                drop = 1;
        }
        if (drop) {                     // a digit too many: it only says which way to round
            if (drop == 1) {
                last = c - '0';
                drop = 2;
            } else if (c != '0')
                sticky = 1;
            if (!point)
                ex++;                   // (it stood in front of the point: the number is ten times that)
            continue;
        }
        if (kept || c != '0')
            kept++;
        memcpy((char *)w, (char *)v, 14);
        if (point)
            scale++;
    }
    if (any && i < n && (s[i] == 'E' || s[i] == 'e')) {
        i++;
        if (i < n && (s[i] == '-' || s[i] == '+'))
            eneg = s[i++] == '-';
        if (i >= n)
            return 0;
        while (i < n && s[i] >= '0' && s[i] <= '9' && e < 400)
            e = e * 10 + (s[i++] - '0');
        ex += eneg ? -e : e;
    }
    while (i < n && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    if (i != n || !any)
        return 0;
    if (last > 5 || (last == 5 && (sticky || (w[0] & 1))))
        cs_winc(w, 7);
    scale -= ex;                        // the exponent moves the point
    while (scale < 0) {
        if (cs_wmul(w, 7, 10) || w[6])
            return 0;
        scale++;
    }
    while (scale > 28) {                // too small for 28 digits behind the point: the end is rounded off
        last = cs_wdiv(w, 7, 10);
        scale--;
        if (scale == 28 && last >= 5)
            cs_winc(w, 7);
    }
    if (w[6])
        return 0;
    if (most < 29)                      // (from a double: no zeroes at the end)
        while (scale > 0) {
            memcpy((char *)v, (char *)w, 14);
            if (cs_wdiv(v, 7, 10))
                break;
            memcpy((char *)w, (char *)v, 14);
            scale--;
        }
    cs_mmake(out, w, scale, neg);
    return 1;
}

char cs_mparse(char *s, cs_M *out)      // decimal.TryParse
{
    if (cs_mtext(s, out, 29))
        return 1;
    out->lo = out->mid = out->hi = out->sf = 0;
    return 0;
}
#endif

//@ cs_tom: cs_mparse X_ARGNULL X_FORMAT
#ifdef CS_cs_tom
cs_M *cs_tom(cs_M *out, char *s)        // decimal.Parse
{
    if (!s)
        cs_err(CS_K_ARGNULL, "ArgumentNull", "Value cannot be null. (Parameter 's')");
    if (!cs_mparse(s, out))
        cs_err(CS_K_FORMAT, "Format", "The input string was not in a correct format.");
    return out;
}
#endif

//@ cs_mfd: cs_mparse cs_dtos
#ifdef CS_cs_mfd
cs_M *cs_mfd(cs_M *out, cs_Q *d, char digits)   // a double as a decimal: its first 15 digits (a float's 7)
{
    if (!cs_mtext(cs_dtos(d), out, digits))
        cs_mover();
    return out;
}
#endif

//@ cs_mtd: cs_mtos cs_dparse
#ifdef CS_cs_mtd
cs_Q *cs_mtd(cs_Q *out, cs_M *a)        // a decimal as a double: the nearest one
{
    cs_dparse(cs_mtos(a), out);
    return out;
}
#endif

//@ cs_mhash: cs_mcore
#ifdef CS_cs_mhash
long cs_mhash(cs_M *a)                  // GetHashCode: 1.0 and 1.00 are equal, so the zeroes at the end do not count
{
    unsigned w[6], v[6];
    cs_wload(w, a, 6);
    while (!cs_wzero(w, 6)) {
        memcpy((char *)v, (char *)w, 12);
        if (cs_wdiv(v, 6, 10))
            break;
        memcpy((char *)w, (char *)v, 12);
    }
    return (long)(w[0] ^ w[2] ^ w[4]) | ((long)(w[1] ^ w[3] ^ w[5]) << 16);
}
#endif
