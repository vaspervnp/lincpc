// csrt.cpp - what a C# program of LinCPC stands on
//
// tools/lcs.py turns a C# source into C++ for tools/lcc.py and puts this file
// in front of it. It holds the three things C# takes for granted and a CPC
// does not have: memory that comes back by itself (a garbage collector),
// strings that know their length, and the classes of the library the
// program names (Console, string, List<T> ...).
//
// Only what a program uses is compiled: every routine below stands between
// "#ifdef CS_name" and "#endif", and a line "//@ name: others" says which
// other routines it calls. lcs.py reads those lines and defines the names.
//
// What a reference is. Everything a C# program makes with new, and every
// string it puts together, is a block of the heap:
//
//      tag (1 byte)   word (2 bytes)   the thing itself ...
//                                      ^ the reference points here
//
//   an object      word: its size in bytes; it begins with the address of
//                  its class's table of virtual functions
//   an array       word: its Length; then the elements, 1, 2 or 4 bytes each
//   a string       word: its Length; then the characters and a 0, so that it
//                  is a C string as well
//
// so Length is always the word in front of the reference, and a string
// constant of the program, which is no block of the heap, has that word too.
//
// The collector. Nothing is counted while the program runs. When the heap
// is full, everything that can still be reached is marked: from the stack
// (every word on it that points into the heap counts: it may be a reference),
// from the static fields (cs_statics(), which lcs.py writes) and from there
// through the fields of objects (each class's cs_scan(), written by lcs.py)
// and the elements of arrays. What is not marked becomes free. Blocks do not
// move, so a reference stays good for as long as something holds it.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#pragma new cs_new

class Object {
public:
    virtual char *ToString();
    virtual void cs_scan();             // marks what this object refers to
    virtual int cs_isa(int id);         // is it of class number id, or of one that extends it?
};

// the tag of a block: what it is (3 bits), the size of an array's elements as a shift (2 bits), two marks
enum { CS_FREE = 0, CS_OBJ = 1, CS_VALS = 2, CS_STR = 3, CS_REFS = 4 };
enum { CS_MARK = 0x40, CS_GREY = 0x80 };

char *cs_heap;                          // the first block
char *cs_top;                           // behind the last one; from here to the stack nothing is used
char *cs_rover;                         // where the search for a free block goes on
char *cs_stack;                         // where the stack was when the program started
char *cs_wait[16];                      // the collector: blocks that are marked and not looked at yet,
char cs_waits;                          // how many,
char *cs_cand[24];                      // and words of the stack that point into the heap, in order
char cs_cands;
unsigned cs_reserve;                    // bytes the heap leaves to the stack
unsigned cs_gcs;                        // collections so far
char cs_more;
char **cs_args;                         // string[] args
char *cs_bb;                            // a string that is being put together, and
unsigned cs_bn;                         // how many characters it has

const char cs_empty_[] = "\000\000";
const char cs_true_[] = "\004\000True";
const char cs_false_[] = "\005\000False";

void cs_statics();                      // (lcs.py writes it: the static fields that are references)
void cs_fatal(char *kind, char *text);
char *cs_get(unsigned n, char tag, unsigned w);
char *cs_new(unsigned n);
char *cs_newstr(unsigned len);
char *cs_newarr(long n, char shift, char kind);
void cs_mark(char *p);
void cs_collect();
unsigned cs_fmtl(long v, char *t);
unsigned cs_fmtu(unsigned long v, char *t);
void cs_broom(unsigned more);
void cs_bs(char *s);
char *cs_bend();
char *cs_substr(char *s, long from, long n);
long cs_indexof(char *s, char *what, long from);

// ---- the heap ------------------------------------------------------------------

unsigned cs_bsize(char *b)              // the bytes a block takes, its three in front and all
{
    char k = b[0] & 7;
    unsigned w = *(unsigned *)(b + 1);
    if (k < CS_VALS)
        return w + 3;
    if (k == CS_STR)
        return w + 4;
    return (w << ((b[0] >> 3) & 3)) + 3;
}

void cs_fatal(char *kind, char *text)   // what .NET says when nobody catches an exception
{
    write(2, "Unhandled exception. System.", 28);
    write(2, kind, strlen(kind));
    if (text) {
        write(2, ": ", 2);
        write(2, text, strlen(text));
    }
    write(2, "\n", 1);
    exit(1);
}

void cs_mark(char *p)                   // p is a reference something alive holds, or null, or a constant
{
    char *b;
    char k;
    if ((unsigned)p < (unsigned)cs_heap || (unsigned)p >= (unsigned)cs_top)
        return;
    b = p - 3;
    if (b[0] & CS_MARK)
        return;
    k = b[0] & 7;
    if (k == CS_OBJ || k == CS_REFS) {  // it refers to others itself: to be looked at
        b[0] |= CS_MARK | CS_GREY;
        if (cs_waits < 16)
            cs_wait[cs_waits++] = b;
        else
            cs_more = 1;                // (no room to remember it: the heap is gone through for those)
    } else
        b[0] |= CS_MARK;
}

void cs_look(char *b)                   // mark what the block at b refers to
{
    char **q;
    unsigned i, n;
    Object *o;
    b[0] &= 0x7F;
    if ((b[0] & 7) == CS_OBJ) {
        if (*(unsigned *)(b + 3)) {     // (an object whose constructor has not begun has no table yet)
            o = (Object *)(b + 3);
            o->cs_scan();
        }
        return;
    }
    n = *(unsigned *)(b + 1);
    q = (char **)(b + 3);
    for (i = 0; i < n; i++)
        cs_mark(q[i]);
}

void cs_drain()
{
    char *b;
    while (cs_waits) {
        b = cs_wait[--cs_waits];
        if (b[0] & CS_GREY)
            cs_look(b);
    }
}

void cs_owners()                        // the blocks the words in cs_cand point into are alive
{
    char *b = cs_heap;
    char *end;
    char i = 0;
    while (i < cs_cands) {
        end = b + cs_bsize(b);
        while (i < cs_cands && (unsigned)cs_cand[i] < (unsigned)end) {
            if (b[0] & 7)
                cs_mark(b + 3);
            i++;
        }
        b = end;
    }
    cs_cands = 0;
}

void cs_collect()
{
    char probe;
    char *s = &probe;
    char *b;
    char *last = 0;
    unsigned size;
    char i;
    cs_gcs++;
    cs_more = 0;
    cs_waits = 0;
    cs_cands = 0;
    while ((unsigned)s < (unsigned)cs_stack) {          // the stack: whatever looks like a reference is one
        b = *(char **)s;
        s++;
        if ((unsigned)b < (unsigned)cs_heap || (unsigned)b >= (unsigned)cs_top)
            continue;
        if (cs_cands == 24)
            cs_owners();
        i = cs_cands;                   // kept in order, so that one walk through the heap finds them all
        while (i && (unsigned)cs_cand[i - 1] > (unsigned)b) {
            cs_cand[i] = cs_cand[i - 1];
            i--;
        }
        if (i && cs_cand[i - 1] == b) { // (there already)
            while (i < cs_cands) {
                cs_cand[i] = cs_cand[i + 1];
                i++;
            }
            continue;
        }
        cs_cand[i] = b;
        cs_cands++;
    }
    cs_owners();
    cs_mark((char *)cs_args);
    cs_mark(cs_bb);
    cs_statics();
    cs_drain();                         // and what those refer to, until nothing new turns up
    while (cs_more) {
        cs_more = 0;
        b = cs_heap;
        while ((unsigned)b < (unsigned)cs_top) {
            size = cs_bsize(b);
            if (b[0] & CS_GREY) {
                cs_look(b);
                cs_drain();
            }
            b += size;
        }
    }
    b = cs_heap;                        // what was not reached is free; free neighbours become one
    while ((unsigned)b < (unsigned)cs_top) {
        size = cs_bsize(b);
        if (b[0] & CS_MARK) {
            b[0] &= 0x3F;
            last = 0;
        } else {
#ifdef CS_STRESS
            memset(b + 3, 0xDD, size - 3);      // (the test of the collector: what is freed is spoiled at once)
#endif
            if (last)
                *(unsigned *)(last + 1) += size;
            else {
                b[0] = CS_FREE;
                *(unsigned *)(b + 1) = size - 3;
                last = b;
            }
        }
        b += size;
    }
    if (last) {
        cs_top = last;                  // a free end goes back to the room between heap and stack
        setbrk(cs_top);
    }
    cs_rover = cs_heap;
}

char *cs_fit(unsigned need)             // a free block for need bytes, from the rover on: the block, or 0
{
    char *b = cs_rover;
    char *r;
    unsigned size;
    while ((unsigned)b < (unsigned)cs_top) {
        size = cs_bsize(b);
        if ((b[0] & 7) == CS_FREE && (size == need || size >= need + 3)) {
            if (size != need) {         // what is left of it stays a free block
                r = b + need;
                r[0] = CS_FREE;
                *(unsigned *)(r + 1) = size - need - 3;
            }
            cs_rover = b + need;
            return b;
        }
        b += size;
    }
    return 0;
}

char *cs_get(unsigned n, char tag, unsigned w)  // a block for n bytes, all zero: the reference to it
{
    char probe;
    unsigned need = n + 3;
    char *b;
    if (n > 0x3F00)
        cs_fatal("OutOfMemoryException", 0);
#ifdef CS_STRESS
    cs_collect();                       // (the test of the collector: before every single block)
#endif
    b = cs_fit(need);
    if (!b) {
        if ((unsigned)cs_top + need + cs_reserve >= (unsigned)&probe) {
            cs_collect();
            b = cs_fit(need);
        }
        if (!b) {
            if ((unsigned)cs_top + need + cs_reserve >= (unsigned)&probe)
                cs_fatal("OutOfMemoryException", "Insufficient memory to continue the execution of the program.");
            b = cs_top;
            cs_top += need;
            cs_rover = cs_top;
            setbrk(cs_top);             // (the stack must stay above it: see stackguard)
        }
    }
    b[0] = tag;
    *(unsigned *)(b + 1) = w;
    memset(b + 3, 0, n);
    return b + 3;
}

char *cs_new(unsigned n)                // new Class: the compiler calls this (#pragma new)
{
    return cs_get(n, CS_OBJ, n);
}

char *cs_newstr(unsigned len)           // a string of len characters, all 0 for now
{
    return cs_get(len + 1, CS_STR, len);
}

//@ cs_newarr:
#ifdef CS_cs_newarr
char *cs_newarr(long n, char shift, char kind)  // new T[n]: elements of 1 << shift bytes
{
    if (n < 0 || n > (0x3F00 >> shift))
        cs_fatal(n < 0 ? "OverflowException" : "OutOfMemoryException", n < 0 ? "Arithmetic operation resulted in an overflow." : 0);
    return cs_get((unsigned)n << shift, kind | (shift << 3), (unsigned)n);
}
#endif

char *Object::ToString() { return (char *)cs_empty_ + 2; }
void Object::cs_scan() { }
int Object::cs_isa(int id) { return id == 0; }

void cs_init(int argc, char **argv, unsigned reserve)   // first thing in main
{
    int i;
    char *s;
    unsigned n;
    cs_heap = malloc(0);
    cs_top = cs_heap;
    cs_rover = cs_heap;
    cs_stack = (char *)&argc + 6;
    cs_reserve = reserve;
    stackguard();
    cs_args = (char **)cs_get((argc - 1) * 2, CS_REFS | 8, argc - 1);
    for (i = 1; i < argc; i++) {
        n = strlen(argv[i]);
        s = cs_newstr(n);
        memcpy(s, argv[i], n);
        cs_args[i - 1] = s;
    }
}

// ---- errors the program makes --------------------------------------------------

//@ cs_range:
#ifdef CS_cs_range
void cs_range()
{
    cs_fatal("IndexOutOfRangeException", "Index was outside the bounds of the array.");
}
#endif

//@ cs_e1: cs_range
#ifdef CS_cs_e1
char *cs_e1(char *a, long i)            // &a[i] of an array of bytes, the index looked at
{
    if (i < 0 || i >= (long)((unsigned *)a)[-1])
        cs_range();
    return a + (unsigned)i;
}
#endif

//@ cs_e2: cs_range
#ifdef CS_cs_e2
char *cs_e2(char *a, long i)
{
    if (i < 0 || i >= (long)((unsigned *)a)[-1])
        cs_range();
    return a + ((unsigned)i << 1);
}
#endif

//@ cs_e4: cs_range
#ifdef CS_cs_e4
char *cs_e4(char *a, long i)
{
    if (i < 0 || i >= (long)((unsigned *)a)[-1])
        cs_range();
    return a + ((unsigned)i << 2);
}
#endif

//@ cs_chr: cs_range
#ifdef CS_cs_chr
char cs_chr(char *s, long i)            // s[i]
{
    if (i < 0 || i >= (long)((unsigned *)s)[-1])
        cs_range();
    return s[(unsigned)i];
}
#endif

//@ cs_cast:
#ifdef CS_cs_cast
Object *cs_cast(Object *o, int id)      // (Class)o: o, if it is one
{
    if (o && !o->cs_isa(id))
        cs_fatal("InvalidCastException", "Unable to cast object to the type asked for.");
    return o;
}
#endif

//@ cs_as:
#ifdef CS_cs_as
Object *cs_as(Object *o, int id)        // o as Class
{
    if (o && !o->cs_isa(id))
        return 0;
    return o;
}
#endif

//@ cs_is:
#ifdef CS_cs_is
char cs_is(Object *o, int id)           // o is Class
{
    return o && o->cs_isa(id);
}
#endif

//@ cs_throw:
#ifdef CS_cs_throw
void cs_throw(char *kind, char *message)        // throw: nobody catches yet
{
    cs_fatal(kind, message);
}
#endif

// ---- numbers as text -----------------------------------------------------------

//@ cs_fmtu:
#ifdef CS_cs_fmtu
const unsigned long cs_p10[] = { 1000000000, 100000000, 10000000, 1000000, 100000, 10000 };
const unsigned cs_q10[] = { 10000, 1000, 100, 10 };

unsigned cs_fmtu(unsigned long v, char *t)      // v in decimal at t (no 0 behind it): how many characters
{
    unsigned n = 0;
    unsigned w;
    char i = 0;
    char d;
    if (v > 65535) {                    // (no division: a power of ten is taken away as often as it fits)
        for (; i < 6; i++) {
            d = '0';
            while (v >= cs_p10[i]) {
                v -= cs_p10[i];
                d++;
            }
            if (n || d != '0')
                t[n++] = d;
        }
        i = 1;
    }
    w = (unsigned)v;
    for (; i < 4; i++) {
        d = '0';
        while (w >= cs_q10[i]) {
            w -= cs_q10[i];
            d++;
        }
        if (n || d != '0')
            t[n++] = d;
    }
    t[n++] = '0' + (char)w;
    return n;
}
#endif

//@ cs_fmtl: cs_fmtu
#ifdef CS_cs_fmtl
unsigned cs_fmtl(long v, char *t)
{
    if (v < 0) {
        t[0] = '-';
        return cs_fmtu((unsigned long)(0 - v), t + 1) + 1;
    }
    return cs_fmtu((unsigned long)v, t);
}
#endif

//@ cs_fmtx:
#ifdef CS_cs_fmtx
unsigned cs_fmtx(unsigned long v, char *t, int width, char upper)       // hexadecimal, at least width digits
{
    char d[8];
    int n = 0;
    int i;
    char c;
    do {
        c = (char)v & 15;
        d[n++] = c < 10 ? '0' + c : (upper ? 'A' : 'a') + c - 10;
        v = v >> 4;
    } while (v);
    while (n < width && n < 8)
        d[n++] = '0';
    for (i = 0; i < n; i++)
        t[i] = d[n - 1 - i];
    return n;
}
#endif

// ---- strings put together -------------------------------------------------------
// a + b + c and $"..." become: cs_b0(), a piece at a time, cs_bend(). The pieces
// are worked out before cs_b0(), so one such run never starts inside another.

//@ cs_broom:
#ifdef CS_cs_broom
void cs_broom(unsigned more)            // room for more characters in the string being put together
{
    unsigned cap = cs_bb ? ((unsigned *)cs_bb)[-1] : 0;
    char *nb;
    if (cs_bn + more <= cap)
        return;
    cap = cap * 2;
    if (cap < cs_bn + more)
        cap = cs_bn + more;
    if (cap < 32)
        cap = 32;
    nb = cs_newstr(cap);
    if (cs_bn)
        memcpy(nb, cs_bb, cs_bn);
    cs_bb = nb;
}
#endif

//@ cs_b0:
#ifdef CS_cs_b0
void cs_b0() { cs_bn = 0; }
#endif

//@ cs_bs: cs_broom
#ifdef CS_cs_bs
void cs_bs(char *s)                     // a string (null adds nothing)
{
    unsigned n;
    if (!s)
        return;
    n = ((unsigned *)s)[-1];
    cs_broom(n);
    memcpy(cs_bb + cs_bn, s, n);
    cs_bn += n;
}
#endif

//@ cs_bc: cs_broom
#ifdef CS_cs_bc
void cs_bc(char c)
{
    cs_broom(1);
    cs_bb[cs_bn++] = c;
}
#endif

//@ cs_bi: cs_broom cs_fmtl
#ifdef CS_cs_bi
void cs_bi(long v)
{
    cs_broom(11);
    cs_bn += cs_fmtl(v, cs_bb + cs_bn);
}
#endif

//@ cs_bu: cs_broom cs_fmtu
#ifdef CS_cs_bu
void cs_bu(unsigned long v)
{
    cs_broom(10);
    cs_bn += cs_fmtu(v, cs_bb + cs_bn);
}
#endif

//@ cs_bz: cs_bs
#ifdef CS_cs_bz
void cs_bz(char b)                      // a bool
{
    cs_bs(b ? (char *)cs_true_ + 2 : (char *)cs_false_ + 2);
}
#endif

//@ cs_bx: cs_broom cs_fmtx
#ifdef CS_cs_bx
void cs_bx(unsigned long v, int width, char upper)      // {v:X4}
{
    cs_broom(8);
    cs_bn += cs_fmtx(v, cs_bb + cs_bn, width, upper);
}
#endif

//@ cs_bd: cs_broom cs_fmtl
#ifdef CS_cs_bd
void cs_bd(long v, int width)           // {v:D5}: at least width digits
{
    char t[12];
    unsigned n = cs_fmtl(v, t);
    unsigned k = 0;
    cs_broom(n + width);
    if (t[0] == '-') {
        cs_bb[cs_bn++] = '-';
        k = 1;
    }
    while ((int)(n - k) < width) {
        cs_bb[cs_bn++] = '0';
        width--;
    }
    memcpy(cs_bb + cs_bn, t + k, n - k);
    cs_bn += n - k;
}
#endif

//@ cs_bpad: cs_broom
#ifdef CS_cs_bpad
void cs_bpad(unsigned from, int width)  // {x,8} and {x,-8}: what was added since from fills width columns
{
    unsigned n = cs_bn - from;
    unsigned w = width < 0 ? 0 - width : width;
    unsigned pad;
    if (n >= w)
        return;
    pad = w - n;
    cs_broom(pad);
    if (width > 0) {                    // to the right: blanks in front
        memmove(cs_bb + from + pad, cs_bb + from, n);
        memset(cs_bb + from, ' ', pad);
    } else
        memset(cs_bb + cs_bn, ' ', pad);
    cs_bn += pad;
}
#endif

//@ cs_bend:
#ifdef CS_cs_bend
char *cs_bend()                         // the string that was put together
{
    char *r;
    if (!cs_bn)
        return (char *)cs_empty_ + 2;
    r = cs_newstr(cs_bn);
    memcpy(r, cs_bb, cs_bn);
    if (((unsigned *)cs_bb)[-1] > 128)
        cs_bb = 0;                      // (a long one is not kept for the next time)
    return r;
}
#endif

//@ cs_bw: cs_broom
#ifdef CS_cs_bw
void cs_bw(char nl)                     // Console.Write of what was put together (and the end of the line)
{
    if (nl) {
        cs_broom(1);
        cs_bb[cs_bn++] = 10;
    }
    if (cs_bn)
        write(1, cs_bb, cs_bn);
}
#endif

//@ cs_itos: cs_fmtl
#ifdef CS_cs_itos
char *cs_itos(long v)                   // int.ToString()
{
    char t[12];
    unsigned n = cs_fmtl(v, t);
    char *r = cs_newstr(n);
    memcpy(r, t, n);
    return r;
}
#endif

//@ cs_utos: cs_fmtu
#ifdef CS_cs_utos
char *cs_utos(unsigned long v)
{
    char t[12];
    unsigned n = cs_fmtu(v, t);
    char *r = cs_newstr(n);
    memcpy(r, t, n);
    return r;
}
#endif

//@ cs_ctos:
#ifdef CS_cs_ctos
char *cs_ctos(char c)                   // char.ToString()
{
    char *r = cs_newstr(1);
    r[0] = c;
    return r;
}
#endif

//@ cs_ztos:
#ifdef CS_cs_ztos
char *cs_ztos(char b)                   // bool.ToString()
{
    return b ? (char *)cs_true_ + 2 : (char *)cs_false_ + 2;
}
#endif

//@ cs_ostr:
#ifdef CS_cs_ostr
char *cs_ostr(Object *o)                // an object as text: null is ""
{
    if (!o)
        return (char *)cs_empty_ + 2;
    return o->ToString();
}
#endif

// ---- Console ---------------------------------------------------------------------

//@ cs_w:
#ifdef CS_cs_w
void cs_w(char *s)                      // Console.Write(string)
{
    if (s)
        write(1, s, ((unsigned *)s)[-1]);
}
#endif

//@ cs_nl:
#ifdef CS_cs_nl
void cs_nl()
{
    write(1, "\n", 1);
}
#endif

//@ cs_wl: cs_w cs_nl
#ifdef CS_cs_wl
void cs_wl(char *s)                     // Console.WriteLine(string)
{
    cs_w(s);
    cs_nl();
}
#endif

//@ cs_wi: cs_fmtl
#ifdef CS_cs_wi
void cs_wi(long v)
{
    char t[12];
    write(1, t, cs_fmtl(v, t));
}
#endif

//@ cs_wu: cs_fmtu
#ifdef CS_cs_wu
void cs_wu(unsigned long v)
{
    char t[12];
    write(1, t, cs_fmtu(v, t));
}
#endif

//@ cs_wc:
#ifdef CS_cs_wc
void cs_wc(char c)
{
    write(1, &c, 1);
}
#endif

//@ cs_wz: cs_w
#ifdef CS_cs_wz
void cs_wz(char b)
{
    cs_w(b ? (char *)cs_true_ + 2 : (char *)cs_false_ + 2);
}
#endif

//@ cs_readline:
#ifdef CS_cs_readline
char *cs_readline()                     // Console.ReadLine(): null at the end of the input
{
    char t[160];
    int n = getline(t, 160);
    char *r;
    if (n < 0)
        return 0;
    if (!n)
        return (char *)cs_empty_ + 2;
    r = cs_newstr(n);
    memcpy(r, t, n);
    return r;
}
#endif

// ---- string ----------------------------------------------------------------------

//@ cs_streq:
#ifdef CS_cs_streq
char cs_streq(char *a, char *b)         // a == b for strings: the same characters
{
    unsigned n;
    if (a == b)
        return 1;
    if (!a || !b)
        return 0;
    n = ((unsigned *)a)[-1];
    if (n != ((unsigned *)b)[-1])
        return 0;
    return memcmp(a, b, n) == 0;
}
#endif

//@ cs_strnone:
#ifdef CS_cs_strnone
char cs_strnone(char *s)                // string.IsNullOrEmpty
{
    return !s || !((unsigned *)s)[-1];
}
#endif

//@ cs_isdigit:
#ifdef CS_cs_isdigit
char cs_isdigit(char c) { return c >= '0' && c <= '9'; }
#endif

//@ cs_isupper:
#ifdef CS_cs_isupper
char cs_isupper(char c) { return c >= 'A' && c <= 'Z'; }
#endif

//@ cs_islower:
#ifdef CS_cs_islower
char cs_islower(char c) { return c >= 'a' && c <= 'z'; }
#endif

//@ cs_isletter:
#ifdef CS_cs_isletter
char cs_isletter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
#endif

//@ cs_isalnum:
#ifdef CS_cs_isalnum
char cs_isalnum(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
#endif

//@ cs_isspace:
#ifdef CS_cs_isspace
char cs_isspace(char c) { return c == ' ' || (c >= 9 && c <= 13); }
#endif

//@ cs_toupper:
#ifdef CS_cs_toupper
char cs_toupper(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
#endif

//@ cs_tolower:
#ifdef CS_cs_tolower
char cs_tolower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
#endif

//@ cs_abs:
#ifdef CS_cs_abs
long cs_abs(long v) { return v < 0 ? 0 - v : v; }
#endif

//@ cs_min:
#ifdef CS_cs_min
long cs_min(long a, long b) { return a < b ? a : b; }
#endif

//@ cs_max:
#ifdef CS_cs_max
long cs_max(long a, long b) { return a > b ? a : b; }
#endif

//@ cs_cmp:
#ifdef CS_cs_cmp
long cs_cmp(long a, long b) { return a < b ? -1 : a > b ? 1 : 0; }
#endif

//@ cs_strcmp:
#ifdef CS_cs_strcmp
long cs_strcmp(char *a, char *b)        // string.CompareOrdinal: below 0, 0, above 0
{
    unsigned na, nb, i;
    if (a == b)
        return 0;
    if (!a)
        return -1;
    if (!b)
        return 1;
    na = ((unsigned *)a)[-1];
    nb = ((unsigned *)b)[-1];
    for (i = 0; i < na && i < nb; i++)
        if (a[i] != b[i])
            return (long)a[i] - (long)b[i];
    return (long)na - (long)nb;
}
#endif

//@ cs_substr:
#ifdef CS_cs_substr
char *cs_substr(char *s, long from, long n)     // s.Substring(from, n); n below 0: to the end
{
    unsigned len = ((unsigned *)s)[-1];
    char *r;
    if (n < 0)
        n = (long)len - from;
    if (from < 0 || n < 0 || from + n > (long)len)
        cs_fatal("ArgumentOutOfRangeException", "Index and length must refer to a location within the string.");
    if (!n)
        return (char *)cs_empty_ + 2;
    r = cs_newstr((unsigned)n);
    memcpy(r, s + (unsigned)from, (unsigned)n);
    return r;
}
#endif

//@ cs_indexof:
#ifdef CS_cs_indexof
long cs_indexof(char *s, char *what, long from) // s.IndexOf(what, from): -1 when it is not there
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned n = ((unsigned *)what)[-1];
    unsigned i;
    if (from < 0 || from > (long)len)
        cs_fatal("ArgumentOutOfRangeException", "Index was out of range.");
    if (n > len)
        return -1;
    for (i = (unsigned)from; i + n <= len; i++)
        if (memcmp(s + i, what, n) == 0)
            return (long)i;
    return -1;
}
#endif

//@ cs_indexofc:
#ifdef CS_cs_indexofc
long cs_indexofc(char *s, char c, long from)
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned i;
    if (from < 0 || from > (long)len)
        cs_fatal("ArgumentOutOfRangeException", "Index was out of range.");
    for (i = (unsigned)from; i < len; i++)
        if (s[i] == c)
            return (long)i;
    return -1;
}
#endif

//@ cs_lastindexofc:
#ifdef CS_cs_lastindexofc
long cs_lastindexofc(char *s, char c)
{
    unsigned i = ((unsigned *)s)[-1];
    while (i) {
        i--;
        if (s[i] == c)
            return (long)i;
    }
    return -1;
}
#endif

//@ cs_starts:
#ifdef CS_cs_starts
char cs_starts(char *s, char *what)
{
    unsigned n = ((unsigned *)what)[-1];
    return n <= ((unsigned *)s)[-1] && memcmp(s, what, n) == 0;
}
#endif

//@ cs_ends:
#ifdef CS_cs_ends
char cs_ends(char *s, char *what)
{
    unsigned n = ((unsigned *)what)[-1];
    unsigned len = ((unsigned *)s)[-1];
    return n <= len && memcmp(s + len - n, what, n) == 0;
}
#endif

//@ cs_case:
#ifdef CS_cs_case
char *cs_case(char *s, char upper)      // ToUpper() and ToLower(): the letters a to z
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned i;
    char c;
    char *r;
    if (!len)
        return s;
    r = cs_newstr(len);
    for (i = 0; i < len; i++) {
        c = s[i];
        if (upper && c >= 'a' && c <= 'z')
            c -= 32;
        else if (!upper && c >= 'A' && c <= 'Z')
            c += 32;
        r[i] = c;
    }
    return r;
}
#endif

//@ cs_trim: cs_substr
#ifdef CS_cs_trim
char *cs_trim(char *s, char ends)       // Trim(): 1 the start, 2 the end, 3 both
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned a = 0;
    unsigned b = len;
    if (ends & 1)
        while (a < b && (s[a] == ' ' || (s[a] >= 9 && s[a] <= 13)))
            a++;
    if (ends & 2)
        while (b > a && (s[b - 1] == ' ' || (s[b - 1] >= 9 && s[b - 1] <= 13)))
            b--;
    if (a == 0 && b == len)
        return s;
    return cs_substr(s, (long)a, (long)(b - a));
}
#endif

//@ cs_pad:
#ifdef CS_cs_pad
char *cs_pad(char *s, long width, char c, char left)    // PadLeft and PadRight
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned w;
    char *r;
    if (width < 0)
        cs_fatal("ArgumentOutOfRangeException", "Non-negative number required.");
    w = (unsigned)width;
    if (w <= len)
        return s;
    r = cs_newstr(w);
    if (left) {
        memset(r, c, w - len);
        memcpy(r + w - len, s, len);
    } else {
        memcpy(r, s, len);
        memset(r + len, c, w - len);
    }
    return r;
}
#endif

//@ cs_replace: cs_indexof cs_broom cs_bs cs_bend cs_substr
#ifdef CS_cs_replace
char *cs_replace(char *s, char *what, char *with)       // s.Replace(what, with)
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned n = ((unsigned *)what)[-1];
    long at = 0;
    long hit;
    if (!n)
        cs_fatal("ArgumentException", "The value cannot be an empty string.");
    hit = cs_indexof(s, what, 0);
    if (hit < 0)
        return s;
    cs_bn = 0;
    while (hit >= 0) {
        cs_broom((unsigned)(hit - at));
        memcpy(cs_bb + cs_bn, s + (unsigned)at, (unsigned)(hit - at));
        cs_bn += (unsigned)(hit - at);
        cs_bs(with);
        at = hit + n;
        hit = cs_indexof(s, what, at);
    }
    cs_broom(len - (unsigned)at);
    memcpy(cs_bb + cs_bn, s + (unsigned)at, len - (unsigned)at);
    cs_bn += len - (unsigned)at;
    return cs_bend();
}
#endif

//@ cs_replacec:
#ifdef CS_cs_replacec
char *cs_replacec(char *s, char a, char b)
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned i;
    char *r;
    if (!len)
        return s;
    r = cs_newstr(len);
    for (i = 0; i < len; i++)
        r[i] = s[i] == a ? b : s[i];
    return r;
}
#endif

//@ cs_split: cs_substr
#ifdef CS_cs_split
char **cs_split(char *s, char c)        // s.Split(c): the pieces between the c's
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned i;
    unsigned n = 1;
    unsigned from = 0;
    unsigned k = 0;
    char **r;
    for (i = 0; i < len; i++)
        if (s[i] == c)
            n++;
    r = (char **)cs_get(n * 2, CS_REFS | 8, n);
    for (i = 0; i <= len; i++)
        if (i == len || s[i] == c) {
            r[k++] = cs_substr(s, (long)from, (long)(i - from));
            from = i + 1;
        }
    return r;
}
#endif

//@ cs_join: cs_broom cs_bs cs_bend
#ifdef CS_cs_join
char *cs_join(char *sep, char **a)      // string.Join(sep, array)
{
    unsigned n = ((unsigned *)a)[-1];
    unsigned i;
    cs_bn = 0;
    for (i = 0; i < n; i++) {
        if (i)
            cs_bs(sep);
        cs_bs(a[i]);
    }
    return cs_bend();
}
#endif

//@ cs_repeat:
#ifdef CS_cs_repeat
char *cs_repeat(char c, long n)         // new string(c, n)
{
    char *r;
    if (n < 0)
        cs_fatal("ArgumentOutOfRangeException", "Count cannot be less than zero.");
    if (!n)
        return (char *)cs_empty_ + 2;
    r = cs_newstr((unsigned)n);
    memset(r, c, (unsigned)n);
    return r;
}
#endif

//@ cs_fromchars:
#ifdef CS_cs_fromchars
char *cs_fromchars(char *a)             // new string(char[]), and string.ToCharArray() the other way
{
    unsigned n = ((unsigned *)a)[-1];
    char *r;
    if (!n)
        return (char *)cs_empty_ + 2;
    r = cs_newstr(n);
    memcpy(r, a, n);
    return r;
}
#endif

//@ cs_tochars:
#ifdef CS_cs_tochars
char *cs_tochars(char *s)
{
    unsigned n = ((unsigned *)s)[-1];
    char *r = cs_get(n, CS_VALS, n);
    memcpy(r, s, n);
    return r;
}
#endif

//@ cs_parse:
#ifdef CS_cs_parse
char cs_parse(char *s, long *v)         // the number in s: 1, or 0 when s is none
{
    unsigned len;
    unsigned i = 0;
    unsigned long n = 0;
    unsigned long limit = 2147483647;
    char neg = 0;
    char c;
    *v = 0;
    if (!s)
        return 0;
    len = ((unsigned *)s)[-1];
    while (i < len && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    while (len > i && (s[len - 1] == ' ' || (s[len - 1] >= 9 && s[len - 1] <= 13)))
        len--;
    if (i < len && (s[i] == '-' || s[i] == '+')) {
        neg = s[i] == '-';
        i++;
    }
    if (i == len)
        return 0;
    if (neg)
        limit++;
    for (; i < len; i++) {
        c = s[i];
        if (c < '0' || c > '9')
            return 0;
        if (n > 214748364)
            return 0;
        n = n * 10 + (c - '0');
        if (n > limit)
            return 0;
    }
    *v = neg ? 0 - (long)n : (long)n;
    return 1;
}
#endif

//@ cs_toint: cs_parse
#ifdef CS_cs_toint
long cs_toint(char *s)                  // int.Parse
{
    long v;
    if (!s)
        cs_fatal("ArgumentNullException", "Value cannot be null.");
    if (!cs_parse(s, &v))
        cs_fatal("FormatException", "The input string was not in a correct format.");
    return v;
}
#endif

// ---- List<T> ---------------------------------------------------------------------
// One class for every T: the elements are kept in an array of the right kind,
// and the program reaches them through their address.

//@ cs_List:
#ifdef CS_cs_List
class cs_List : public Object {
public:
    char *items;                        // an array; its Length is the room there is
    unsigned count;
    char shift;                         // elements of 1 << shift bytes
    char kind;                          // CS_VALS or CS_REFS
    virtual void cs_scan();
};

void cs_List::cs_scan() { cs_mark(items); }

void cs_argrange()
{
    cs_fatal("ArgumentOutOfRangeException", "Index was out of range. Must be non-negative and less than the size of the collection.");
}

cs_List *cs_lnew(char shift, char kind, long room)      // new List<T>(room)
{
    cs_List *l = new cs_List;
    l->shift = shift;
    l->kind = kind;
    if (room > 0)
        l->items = cs_get((unsigned)room << shift, kind | (shift << 3), (unsigned)room);
    return l;
}

void cs_lroom(cs_List *l)               // room for one more element
{
    unsigned cap = l->items ? ((unsigned *)l->items)[-1] : 0;
    char *n;
    if (l->count < cap)
        return;
    cap = cap ? cap * 2 : 4;
    n = cs_get(cap << l->shift, l->kind | (l->shift << 3), cap);
    if (l->count)
        memcpy(n, l->items, l->count << l->shift);
    l->items = n;
}

char *cs_ladd(cs_List *l)               // Add: the address of the new, last element
{
    cs_lroom(l);
    return l->items + (l->count++ << l->shift);
}

char *cs_lat(cs_List *l, long i)        // list[i]: the address of element i
{
    if (i < 0 || i >= (long)l->count)
        cs_argrange();
    return l->items + ((unsigned)i << l->shift);
}

char *cs_linsert(cs_List *l, long i)    // Insert(i, ...): room is made at i, its address
{
    char *p;
    if (i < 0 || i > (long)l->count)
        cs_argrange();
    cs_lroom(l);
    p = l->items + ((unsigned)i << l->shift);
    memmove(p + (1 << l->shift), p, (l->count - (unsigned)i) << l->shift);
    l->count++;
    return p;
}

void cs_lremoveat(cs_List *l, long i)
{
    char *p;
    if (i < 0 || i >= (long)l->count)
        cs_argrange();
    p = l->items + ((unsigned)i << l->shift);
    l->count--;
    memmove(p, p + (1 << l->shift), (l->count - (unsigned)i) << l->shift);
    memset(l->items + (l->count << l->shift), 0, 1 << l->shift);
}

void cs_lclear(cs_List *l)
{
    if (l->count)
        memset(l->items, 0, l->count << l->shift);
    l->count = 0;
}

long cs_lfind(cs_List *l, long v)       // IndexOf for numbers and references: the bytes are compared
{
    unsigned i;
    unsigned size = 1 << l->shift;
    char *p = l->items;
    for (i = 0; i < l->count; i++) {
        if (memcmp(p, (char *)&v, size) == 0)
            return (long)i;
        p += size;
    }
    return -1;
}

char cs_lrem(cs_List *l, long i)        // Remove(x): i is where x was found, or -1
{
    if (i < 0)
        return 0;
    cs_lremoveat(l, i);
    return 1;
}

char *cs_ltoarray(cs_List *l)           // ToArray()
{
    char *r = cs_get(l->count << l->shift, l->kind | (l->shift << 3), l->count);
    if (l->count)
        memcpy(r, l->items, l->count << l->shift);
    return r;
}
#endif

//@ cs_lfinds: cs_List cs_streq
#ifdef CS_cs_lfinds
long cs_lfinds(cs_List *l, char *s)     // IndexOf for a List<string>: the characters are compared
{
    unsigned i;
    char **p = (char **)l->items;
    for (i = 0; i < l->count; i++)
        if (cs_streq(p[i], s))
            return (long)i;
    return -1;
}
#endif

// ---- StringBuilder ---------------------------------------------------------------

//@ cs_Sb:
#ifdef CS_cs_Sb
class cs_Sb : public Object {
public:
    char *text;                         // a string; its Length is the room there is
    unsigned n;
    virtual void cs_scan();
    virtual char *ToString();
};

void cs_Sb::cs_scan() { cs_mark(text); }

char *cs_Sb::ToString()
{
    char *r;
    if (!n)
        return (char *)cs_empty_ + 2;
    r = cs_newstr(n);
    memcpy(r, text, n);
    return r;
}

cs_Sb *cs_sbnew() { return new cs_Sb; }

char *cs_sbroom(cs_Sb *b, unsigned more)        // room for more characters: where they go
{
    unsigned cap = b->text ? ((unsigned *)b->text)[-1] : 0;
    char *t;
    if (b->n + more > cap) {
        cap = cap * 2;
        if (cap < b->n + more)
            cap = b->n + more;
        if (cap < 16)
            cap = 16;
        t = cs_newstr(cap);
        if (b->n)
            memcpy(t, b->text, b->n);
        b->text = t;
    }
    return b->text + b->n;
}

cs_Sb *cs_sbs(cs_Sb *b, char *s)        // Append(string)
{
    unsigned n;
    if (!s)
        return b;
    n = ((unsigned *)s)[-1];
    memcpy(cs_sbroom(b, n), s, n);
    b->n += n;
    return b;
}

cs_Sb *cs_sbc(cs_Sb *b, char c)
{
    *cs_sbroom(b, 1) = c;
    b->n++;
    return b;
}

cs_Sb *cs_sbclear(cs_Sb *b)
{
    b->n = 0;
    return b;
}
#endif

//@ cs_sbi: cs_Sb cs_fmtl
#ifdef CS_cs_sbi
cs_Sb *cs_sbi(cs_Sb *b, long v)
{
    b->n += cs_fmtl(v, cs_sbroom(b, 11));
    return b;
}
#endif
