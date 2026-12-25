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
// (every word on it that points into the heap counts: it may be a reference;
// all of them lie at even places of it, #pragma evenlocals sees to that),
// from the static fields (cs_statics(), which lcs.py writes) and from there
// through the fields of objects (each class's cs_scan(), written by lcs.py)
// and the elements of arrays. What is not marked becomes free.
//
// Blocks stay where they are until a new one finds no room although enough
// bytes are free, in pieces. Then they move together (cs_compact), all but
// those that a word on the stack points into: whether that word is a reference
// nobody knows, so it cannot be changed. The other references are known to the
// byte (cs_ref gets the address of each) and are changed. So C code that is
// called from C# may keep a pointer into an array for as long as the call lasts.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <setjmp.h>

#pragma new cs_new
#pragma evenlocals
// Where a program's time goes. The loops of the runtime's own routines are left as they are compiled
// (lcc.py, outline). The small routines that every use of an array, a list or a long goes through, and
// every new, are left alone altogether; and of those that are called the most, every part of a large
// program gets a copy of its own, so that such a call never goes from bank to bank (0.2 ms each).
#pragma loops cs_*
#pragma speed cs_sortq cs_mergeq
#pragma speed cs_e1 cs_e2 cs_e4 cs_e8 cs_chr cs_lat cs_ladd cs_new cs_newstr cs_get cs_fit cs_bsize cs_ref
#pragma speed cs_qmov cs_qfi cs_qfu cs_qadd cs_qsub cs_qcmp cs_qcmpu cs_qeq
#pragma speed cs_qmul cs_qdm cs_qdiv cs_fmtq cs_fmtqu cs_fmtl cs_fmtu
#pragma everypart cs_e1 cs_e2 cs_e4 cs_e8 cs_chr cs_lat cs_ladd cs_qmov cs_qfi cs_qfu cs_qadd cs_qsub cs_qcmp cs_qcmpu cs_qeq
#pragma everypart cs_far
// (the runtime's own messages too: what reports an error takes its texts at once and keeps nothing of them)
#pragma everypart cs_err cs_fatal

class cs_List;
class cs_Sb;

struct cs_Q { unsigned long lo; unsigned long hi; };    // eight bytes: a long, a ulong, a double (csnum.cpp)

class Object {
public:
    virtual char *ToString();
    virtual void cs_scan();             // marks what this object refers to
    virtual int cs_isa(int id);         // is it of class number id, of one that extends it, of that interface?
#ifdef CS_TNAME
    virtual char *cs_tname();           // the name of its class, as GetType().FullName has it
#endif
    virtual long GetHashCode();
    virtual char Equals(Object *o);
    virtual Object *cs_copy();          // a struct, a record: another one with the same in it
#ifdef CS_SLOTS
    CS_SLOTS                            // interfaces: a function for each of their methods (lcs.py writes the
#endif                                  // list); a class that has the interface puts its own in
};

// x.Member and a / b: is x null, is b zero? Tested where it stands (lcc.py: #pragma nonzero)
Object *cs_nn(Object *p);
char *cs_ns(char *p);
long cs_nz(long v);
unsigned long cs_nzu(unsigned long v);
void cs_xnull();
void cs_xzero();
#pragma nonzero cs_nn cs_xnull
#pragma nonzero cs_ns cs_xnull
#pragma nonzero cs_nz cs_xzero
#pragma nonzero cs_nzu cs_xzero

// the errors the runtime itself finds: which exception each is
enum { CS_K_INDEX, CS_K_CAST, CS_K_FORMAT, CS_K_OVERFLOW, CS_K_MEMORY, CS_K_NULL, CS_K_ZERO, CS_K_ARGRANGE,
       CS_K_ARGNULL, CS_K_INVALID, CS_K_ARG, CS_K_KEY, CS_K_IO, CS_K_NOFILE, CS_K_NOTSUP };

// the tag of a block: what it is (3 bits), the size of an array's elements as a shift (2 bits), two marks
enum { CS_FREE = 0, CS_OBJ = 1, CS_VALS = 2, CS_STR = 3, CS_REFS = 4 };
enum { CS_MARK = 0x40, CS_GREY = 0x80, CS_PIN = 0x80 };     // (CS_PIN: while blocks move)
enum { CS_HOLE = 8 };                   // with CS_FREE: a single byte that no block can take; with CS_OBJ: the
                                        // object's address is its hash code, so it stays there

char *cs_heap;                          // the first block
char *cs_top;                           // behind the last one; from here to the stack nothing is used
char *cs_rover;                         // where the search for a free block goes on
unsigned cs_nofit;                      // a search of the whole heap found no free block for this many bytes:
                                        // none for so many or more, until something is freed (cs_fit; 0: none)
char *cs_stack;                         // where the stack was when the program started
char *cs_wait[16];                      // the collector: blocks that are marked and not looked at yet,
char cs_waits;                          // how many,
char *cs_cand[24];                      // and words of the stack that point into the heap, in order
char cs_cands;
unsigned cs_reserve;                    // bytes the heap leaves to the stack
unsigned cs_gcs;                        // collections so far
char cs_more;
char cs_mode;                           // what cs_ref does: 0 marks, 1 threads (cs_compact)
char *cs_from;                          // references below this are none of its business: the heap begins there, or,
                                        // in cs_compact, the blocks that may move
char **cs_args;                         // string[] args
char cs_rawtty;                         // Console.ReadKey has the terminal give keys as they are pressed
char *cs_bb;                            // a string that is being put together, and
unsigned cs_bn;                         // how many characters it has

const char cs_empty_[] = "\000\000";
const char cs_true_[] = "\004\000True";
const char cs_false_[] = "\005\000False";

void cs_statics();                      // (lcs.py writes it: the static fields that are references)
void cs_fatal(char *kind, char *text);
void cs_err(char kind, char *name, char *text);
#ifdef CS_TRY
// try: a cs_Try in the function's own variables remembers where its catch is; they form a chain,
// the innermost first. throw takes the first one off and goes there (setjmp and longjmp).
struct cs_Try { cs_Try *up; unsigned sp; unsigned ix; unsigned pc; unsigned far; };
cs_Try *cs_trys;
Object *cs_exc;                         // what was thrown, for the catch that is reached
char cs_oom;
Object *cs_oomexc;                      // the exception for "no memory left", while it is on its way
char cs_dying;                          // nobody caught an exception: its text is being put together
Object *cs_mkexc(char kind, char *text);        // (lcs.py writes it: an exception object for an error of the runtime)
void cs_raise(Object *e);
#endif
char *cs_get(unsigned n, char tag, unsigned w);
char *cs_new(unsigned n);
char *cs_newstr(unsigned len);
char *cs_newarr(long n, char shift, char kind);
void cs_drop(char *p);
char cs_stretch(char *p, unsigned more, unsigned w);
void cs_ref(char **q);
void cs_collect(char *s);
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
        return b[0] == CS_HOLE ? 1 : w + 3;
    if (k == CS_STR)
        return w + 4;
    return (w << ((b[0] >> 3) & 7)) + 3;     // (the shift is bits 3-5: a decimal is 16 bytes, shift 4)
}

void cs_fatal(char *kind, char *text)   // what .NET says when nobody catches an exception
{
    write(2, "Unhandled exception. System.", 28);
    write(2, kind, strlen(kind));
    write(2, "Exception", 9);
    if (text) {
        write(2, ": ", 2);
        write(2, text, strlen(text));
    }
    write(2, "\n", 1);
    stacktrace();                       // "   at 0:01A3 ...": where it was (tools/where.py, the map)
    exit(1);
}

#ifdef CS_TRY
void cs_err(char kind, char *name, char *text)  // an error the runtime found: thrown as an object, to be caught
{
    char *m = 0;
    unsigned n;
    Object *e;
    if (kind == CS_K_MEMORY) {
        if (cs_oom || cs_dying)         // no memory for the exception either, or for the last words: said plainly
            cs_fatal(name, "Insufficient memory to continue the execution of the program.");
        cs_oom = 1;                     // (the object for it may use some of what is kept for the stack)
    } else if (text) {
        n = strlen(text);
        m = cs_newstr(n);
        memcpy(m, text, n);
    }
    e = cs_mkexc(kind, m);
    cs_oomexc = kind == CS_K_MEMORY ? e : 0;
    cs_oom = 0;
    cs_raise(e);
}
#else
void cs_err(char kind, char *name, char *text)  // an error the runtime found, in a program that catches nothing
{
    cs_fatal(name, text);
}
#endif

// The reference at q (cs_scan() and cs_statics() give each of theirs; what it holds may be null, or a
// constant, which is no block): what it refers to is alive, and is marked. Or, in cs_compact, it is
// threaded: the block's word goes to q, and q to the block, so that whoever comes by the block finds
// every reference to it, the word at the end of the chain. An address is 0x4000 or more here and the
// word of a block that is in use 0x3F00 at most.
void cs_ref(char **q)
{
    char *b = *q;
    char k;
    if ((unsigned)b < (unsigned)cs_from || (unsigned)b >= (unsigned)cs_top)
        return;
    if (cs_mode) {
        *(unsigned *)q = *(unsigned *)(b - 2);
        *(unsigned *)(b - 2) = (unsigned)q;
        return;
    }
    b -= 3;
    k = *b;
    if (k & CS_MARK)
        return;
    if ((k & 7) == CS_OBJ || (k & 7) == CS_REFS) {      // it refers to others itself: to be looked at
        *b = k | CS_MARK | CS_GREY;
        if (cs_waits < 16)
            cs_wait[cs_waits++] = b;
        else
            cs_more = 1;                // (no room to remember it: the heap is gone through for those)
    } else
        *b = k | CS_MARK;
}

void cs_unthread(char *b, char *p)      // every reference threaded to the block at b becomes p
{
    unsigned w = *(unsigned *)(b + 1);
    char **q;
    while (w >= 0x4000) {
        q = (char **)w;
        w = (unsigned)*q;
        *q = p;
    }
    *(unsigned *)(b + 1) = w;
}

void cs_look(char *b)                   // cs_ref for everything the block at b refers to
{
    char **q;
    unsigned i, n;
    Object *o;
    if ((b[0] & 7) == CS_OBJ) {
        if (*(unsigned *)(b + 3)) {     // (an object whose constructor has not begun has no table yet)
            o = (Object *)(b + 3);
            o->cs_scan();
        }
        return;
    }
    if ((b[0] & 7) != CS_REFS)
        return;
    n = *(unsigned *)(b + 1);
    q = (char **)(b + 3);
    for (i = 0; i < n; i++)
        cs_ref(q + i);
}

void cs_drain()
{
    char *b;
    while (cs_waits) {
        b = cs_wait[--cs_waits];
        if (b[0] & CS_GREY) {
            b[0] &= 0x7F;
            cs_look(b);
        }
    }
}

void cs_owners(char pin)                // the blocks the words in cs_cand point into are alive (pin: they stay)
{
    char *b = cs_heap;
    char *end;
    char *p;
    char i = 0;
    while (i < cs_cands) {
        end = b + cs_bsize(b);
        while (i < cs_cands && (unsigned)cs_cand[i] < (unsigned)end) {
            if (pin)
                b[0] |= CS_PIN;
            else if (b[0] & 7) {
                p = b + 3;
                cs_ref(&p);
            }
            i++;
        }
        b = end;
    }
    cs_cands = 0;
}

void cs_stackrefs(char *s, char pin)    // the stack from s on: whatever looks like a reference is one
{
    char *b;
    char i;
    cs_cands = 0;
    if (((unsigned)s ^ (unsigned)cs_stack) & 1)
        s++;
    while ((unsigned)s < (unsigned)cs_stack) {
        b = *(char **)s;
        s += 2;
        if ((unsigned)b < (unsigned)cs_heap || (unsigned)b >= (unsigned)cs_top)
            continue;
        if (cs_cands == 24)
            cs_owners(pin);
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
    cs_owners(pin);
}

void cs_roots()                         // cs_ref for every reference that is in no block and not on the stack
{
    cs_ref((char **)&cs_args);
    cs_ref(&cs_bb);
#ifdef CS_TRY
    cs_ref((char **)&cs_exc);
#endif
    cs_statics();
}

void cs_collect(char *s)                // s: where on the stack to begin (above that lie the variables of
{                                       // whoever called the runtime: its own hold what lay there before)
    char probe;
    char *b;
    char *last = 0;
    unsigned size;
    cs_gcs++;
    if ((unsigned)&probe - (unsigned)cs_top > 128)      // what calls that are over left below the stack is wiped out:
        memset(cs_top, 0, (unsigned)&probe - (unsigned)cs_top - 96);    // it would lie in the variables of the next
    cs_more = 0;
    cs_waits = 0;
    cs_from = cs_heap;
    cs_stackrefs(s, 0);
    cs_roots();
    cs_drain();                         // and what those refer to, until nothing new turns up
    while (cs_more) {
        cs_more = 0;
        b = cs_heap;
        while ((unsigned)b < (unsigned)cs_top) {
            size = cs_bsize(b);
            if (b[0] & CS_GREY) {
                b[0] &= 0x7F;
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
        } else if (b[0] == CS_HOLE && !last)
            ;                           // (too small for a block of its own: with the one before, if that goes)
        else {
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
    cs_nofit = 0;
}

// The blocks move down over what is free between them, in two walks through the heap from the first
// free block on. The first threads the references of the static fields and then, block by block, sets
// those that are threaded to it by now to where it will be, and threads its own: so references forward
// are done. The second sets those from behind it. Blocks without anything free between them move
// together, once the walk is past them. A block that the stack points into stays, and what is free in
// front of it is a free block, or holes. (No byte of the heap is needed for this, and no table: Morris,
// 1978; Jonkers, 1979.) After cs_collect.
void cs_compact(char *s)
{
    char walk, k;
    char *b, *to;
    char *run = 0;                      // blocks that move together: from here on,
    char *down;                         // to there
    unsigned size, n;
#ifdef CS_TRY
    char oom = cs_oomexc && cs_oomexc == cs_exc;
#endif
    cs_from = cs_heap;
    while ((unsigned)cs_from < (unsigned)cs_top && *cs_from)
        cs_from += cs_bsize(cs_from);
    if ((unsigned)cs_from >= (unsigned)cs_top)
        return;                         // nothing is free between them
    cs_stackrefs(s, 1);
    cs_mode = 1;
    cs_roots();
    for (b = cs_heap; b != cs_from; b += cs_bsize(b)) {
        b[0] &= ~CS_PIN;
        cs_look(b);
    }
    for (walk = 0; walk < 2; walk++) {
        b = cs_from;
        to = b;
        while ((unsigned)b < (unsigned)cs_top) {
            k = *b;
            if (!(k & 7) || (k & CS_PIN) || (k & 15) == (CS_OBJ | CS_HOLE)) {
                if (run) {
                    memmove(down, run, (unsigned)(b - run));
                    run = 0;
                }
                if (!(k & 7)) {
                    *b = k & 0x7F;
                    b += cs_bsize(b);
                    continue;
                }
                n = (unsigned)(b - to);
                if (walk && n >= 3) {
                    to[0] = CS_FREE;
                    *(unsigned *)(to + 1) = n - 3;
                } else if (walk)
                    memset(to, CS_HOLE, n);
                to = b;
            }
            if (*(unsigned *)(b + 1) >= 0x4000)
                cs_unthread(b, to + 3);
            size = cs_bsize(b);
            if (!walk)
                cs_look(b);
            else {
                *b = k & 0x7F;
                if (!run && to != b) {
                    run = b;
                    down = to;
                }
            }
            to += size;
            b += size;
        }
    }
    if (run)
        memmove(down, run, (unsigned)(cs_top - run));
    cs_mode = 0;
#ifdef CS_STRESS
    memset(to, 0xDD, (unsigned)(cs_top - to));
#endif
    cs_top = to;
    setbrk(cs_top);
    cs_rover = cs_heap;
    cs_nofit = 0;
#ifdef CS_TRY
    if (oom)
        cs_oomexc = cs_exc;
#endif
}

char *cs_fit_in(char *b, char *end, unsigned need);

// A free block for need bytes, from the rover on, and then from the start of the heap up to the
// rover: the block, or 0. (Only from the rover on, a heap that is nearly full would be collected at
// almost every block, for the free ones behind the rover: a tenth of a second each time.) The rover
// is always at the start of a block.
char *cs_fit(unsigned need)
{
    char *b;
    if (cs_nofit && need >= cs_nofit)   // (a heap of many blocks: a whole search is tenths of a second)
        return 0;
    b = cs_fit_in(cs_rover, cs_top, need);
    if (!b && cs_rover != cs_heap)
        b = cs_fit_in(cs_heap, cs_rover, need);
    if (!b)
        cs_nofit = need;
    return b;
}

char *cs_fit_in(char *b, char *end, unsigned need)
{
    char *r;
    unsigned size;
    while ((unsigned)b < (unsigned)end) {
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
    if (!n)                             // an array of no elements is no block: a reference to it would be the
        return (char *)cs_empty_ + 2;   // address behind its header, that is of the block after it
    if (n > 0x3F00)
        cs_err(CS_K_MEMORY, "OutOfMemory", 0);
#ifdef CS_STRESS
    cs_collect((char *)&n);             // (the test of the collector: before every single block)
    cs_compact((char *)&n);
#endif
    b = cs_fit(need);
    if (!b) {
        if (need + cs_reserve >= (unsigned)&probe - (unsigned)cs_top) {     // (as a difference: the heap may
            cs_collect((char *)&n);                                       // lie high enough for a sum to wrap)
            b = cs_fit(need);
            if (!b && need + cs_reserve >= (unsigned)&probe - (unsigned)cs_top) {
                cs_compact((char *)&n); // enough may be free all the same, in pieces
                b = cs_fit(need);
            }
        }
        if (!b) {
#ifdef CS_TRY
            if (need + (cs_oom ? 96 : cs_reserve) >= (unsigned)&probe - (unsigned)cs_top)
#else
            if (need + cs_reserve >= (unsigned)&probe - (unsigned)cs_top)
#endif
                cs_err(CS_K_MEMORY, "OutOfMemory", "Insufficient memory to continue the execution of the program.");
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

//@ cs_gc:
#ifdef CS_cs_gc
void cs_gc()                            // GC.Collect()
{
    char probe;
    cs_collect(&probe);
    cs_compact(&probe);
}
#endif

//@ cs_drop:
#ifdef CS_cs_drop
// A block the runtime made for itself and is done with (the work of a number being written or read, a
// string that outgrew its room while it was put together): free at once. Left to the collector, a
// number on the stack that looks like a reference into it could keep it, and such blocks are large.
void cs_drop(char *p)
{
    char *b = p - 3;
    char *next;
    unsigned size;
    if (!p)
        return;
    size = cs_bsize(b);
    next = b + size;
    if ((unsigned)next < (unsigned)cs_top && !(next[0] & 7))    // a free block behind it: the two are one
        size += cs_bsize(next);
    if (b + size == cs_top) {           // the last block: back to the room between heap and stack
        cs_top = b;
        setbrk(cs_top);
    } else {
        b[0] = CS_FREE;
        *(unsigned *)(b + 1) = size - 3;
    }
    if ((unsigned)cs_rover > (unsigned)b)
        cs_rover = b;
    cs_nofit = 0;
}
#endif

//@ cs_stretch:
#ifdef CS_cs_stretch
// The array or string at p made `more` bytes longer where it stands, w its new Length: 1, or 0 when
// the room behind it is taken (then a new one is made and this one copied, as before). What a list
// holds grows this way while it is filled: nothing is copied, nothing is left behind, and no room
// for the old and the new together has to be found in one piece.
char cs_stretch(char *p, unsigned more, unsigned w)
{
    char probe;
    char *b = p - 3;
    char *next = b + cs_bsize(b);
    char *r;
    unsigned size;
    if ((unsigned)p < (unsigned)cs_heap)        // (the array of no elements)
        return 0;
    if (next == cs_top) {               // the last block: it takes from the room between heap and stack
        if (more + cs_reserve >= (unsigned)&probe - (unsigned)cs_top)
            return 0;
        cs_top += more;
        setbrk(cs_top);
        r = cs_top;
    } else {
        if (next[0] & 7)
            return 0;
        size = cs_bsize(next);          // a free block behind it: it takes from that
        if (size != more && size < more + 3)
            return 0;
        r = next + more;
        if (size != more) {
            r[0] = CS_FREE;
            *(unsigned *)(r + 1) = size - more - 3;
        }
    }
    if (cs_rover == next)
        cs_rover = r;
    *(unsigned *)(b + 1) = w;
    memset(next, 0, more);
    return 1;
}
#endif

//@ cs_newarr: X_OVERFLOW
#ifdef CS_cs_newarr
char *cs_newarr(long n, char shift, char kind)  // new T[n]: elements of 1 << shift bytes
{
    if (n < 0)
        cs_err(CS_K_OVERFLOW, "Overflow", "Arithmetic operation resulted in an overflow.");
    if (n > (0x3F00 >> shift))
        cs_err(CS_K_MEMORY, "OutOfMemory", 0);
    return cs_get((unsigned)n << shift, kind | (shift << 3), (unsigned)n);
}
#endif

#ifdef CS_TNAME
const char cs_object_[] = "\015\000System.Object";
char *Object::cs_tname() { return (char *)cs_object_ + 2; }
char *Object::ToString() { return this->cs_tname(); }
#else
char *Object::ToString() { return (char *)cs_empty_ + 2; }
#endif
void Object::cs_scan() { }
int Object::cs_isa(int id) { return id == 0; }
long Object::GetHashCode()
{
    ((char *)this)[-3] |= CS_HOLE;      // (it stays where it is from now on)
    return (long)(unsigned)this;
}
char Object::Equals(Object *o) { return this == o; }
Object *Object::cs_copy() { return this; }

char *cs_argv0;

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
    cs_argv0 = argv[0];
    cs_args = (char **)cs_get((argc - 1) * 2, CS_REFS | 8, argc - 1);
    for (i = 1; i < argc; i++) {
        n = strlen(argv[i]);
        s = cs_newstr(n);
        memcpy(s, argv[i], n);
        cs_args[i - 1] = s;
    }
}

// ---- errors the program makes --------------------------------------------------

//@ cs_xnull: X_NULL
#ifdef CS_cs_xnull
void cs_xnull()                         // a member of null was asked for
{
    cs_err(CS_K_NULL, "NullReference", "Object reference not set to an instance of an object.");
}
#endif

//@ cs_xzero: X_ZERO
#ifdef CS_cs_xzero
void cs_xzero()
{
    cs_err(CS_K_ZERO, "DivideByZero", "Attempted to divide by zero.");
}
#endif

//@ cs_range: X_INDEX cs_xnull
#ifdef CS_cs_range
void cs_range(char *a)                  // an index that is not in the array a (or there is no array)
{
    if (!a)
        cs_xnull();
    cs_err(CS_K_INDEX, "IndexOutOfRange", "Index was outside the bounds of the array.");
}
#endif

// &a[i] of an array of elements of 1, 2, 4 or 8 bytes, the index looked at; s[i] of a string. They are
// routines of the C library (sdk/lib/libc.asm: __cse1 ...), which take the array in BC and the index in DEHL:
// a call of one is a few instructions where it stands, and the routine some 40 more.
//@ cs_e1: cs_range
#ifdef CS_cs_e1
char *cs_e1(char *a, long i);
#pragma element cs_e1 __cse1 cs_range
#endif

//@ cs_e2: cs_range
#ifdef CS_cs_e2
char *cs_e2(char *a, long i);
#pragma element cs_e2 __cse2 cs_range
#endif

//@ cs_e4: cs_range
#ifdef CS_cs_e4
char *cs_e4(char *a, long i);
#pragma element cs_e4 __cse4 cs_range
#endif

//@ cs_e8: cs_range
#ifdef CS_cs_e8
char *cs_e8(char *a, long i);
#pragma element cs_e8 __cse8 cs_range
#endif

//@ cs_chr: cs_range
#ifdef CS_cs_chr
char cs_chr(char *s, long i);
#pragma element cs_chr __csch cs_range
#endif

// Array.Sort of an array of numbers (prelude.cs: Array.cs_sortn). Numbers that compare equal are the same
// number, so it does not matter where among each other they end up, and a sort of its own can be quicker
// than .NET's, which prelude.cs follows step by step for everything else: quicksort with the median of three,
// the smaller side first (the stack stays short), insertion sort for 12 and fewer.
//@ cs_sortq:
#ifdef CS_cs_sortq
template <class T> void cs_sortq(T *a, int n)
{
    T *l, *r, *m, p, t;
    int k;
    while (n > 12) {
        l = a;
        r = a + (n - 1);
        m = a + (n >> 1);
        if (*m < *l) { t = *m; *m = *l; *l = t; }
        if (*r < *m) {
            t = *r; *r = *m; *m = t;
            if (*m < *l) { t = *m; *m = *l; *l = t; }
        }
        p = *m;                         // a[0] <= p <= a[n - 1]: each search stops at one of them
        for (;;) {
            do l++; while (*l < p);
            do r--; while (p < *r);
            if (l >= r)
                break;
            t = *l; *l = *r; *r = t;
        }
        k = (int)(r - a) + 1;           // a[0 .. k - 1] <= p <= a[k .. n - 1]
        if (k < n - k) {
            cs_sortq(a, k);
            a += k;
            n -= k;
        } else {
            cs_sortq(a + k, n - k);
            n = k;
        }
    }
    for (m = a + 1; m < a + n; m++) {
        t = *m;
        for (l = m; l > a && t < l[-1]; l--)
            *l = l[-1];
        *l = t;
    }
}
#endif

//@ cs_sorti: cs_sortq
#ifdef CS_cs_sorti
void cs_sorti(long *a, int n) { cs_sortq(a, n); }               // int[]
#endif
//@ cs_sortu: cs_sortq
#ifdef CS_cs_sortu
void cs_sortu(unsigned long *a, int n) { cs_sortq(a, n); }      // uint[]
#endif
//@ cs_sorts: cs_sortq
#ifdef CS_cs_sorts
void cs_sorts(int *a, int n) { cs_sortq(a, n); }                // short[]
#endif
//@ cs_sortw: cs_sortq
#ifdef CS_cs_sortw
void cs_sortw(unsigned *a, int n) { cs_sortq(a, n); }           // ushort[]
#endif
//@ cs_sortb: cs_sortq
#ifdef CS_cs_sortb
void cs_sortb(unsigned char *a, int n) { cs_sortq(a, n); }      // byte[], char[]
#endif

// Array.Copy, Fill and Clear of arrays of numbers (prelude.cs), once the arguments are checked there: a
// memmove or a memset, not an element at a time in C#.
//@ cs_amove:
#ifdef CS_cs_amove
template <class T> void cs_amove(T *s, long si, T *d, long di, long n)
{
    memmove(d + (unsigned)di, s + (unsigned)si, (unsigned)n * sizeof(T));
}
#endif
//@ cs_aset:
#ifdef CS_cs_aset
template <class T, class V> void cs_aset(T *a, long i, long n, V v)
{
    T *p = a + (unsigned)i;
    if (sizeof(T) == 1) {
        memset(p, (int)v, (unsigned)n);
        return;
    }
    for (unsigned k = (unsigned)n; k; k--)
        *p++ = (T)v;
}
#endif

// The chains of Dictionary and HashSet (prelude.cs: cs_Hash). buckets[h & (Length - 1)] is the first
// entry of hash h + 1 (0: none), nexts[i] the entry after i (-1: none), hashes[i] the hash of entry i.
//@ cs_hfindi:
#ifdef CS_cs_hfindi
long cs_hfindi(int *buckets, int *hashes, int *nexts, long *keys, long key)    // an int key: where it is, or -1
{
    int h = (int)key, i;
    i = buckets[h & (((unsigned *)buckets)[-1] - 1)] - 1;
    while (i >= 0) {
        if (hashes[i] == h && keys[i] == key)
            return i;
        i = nexts[i];
    }
    return -1;
}
#endif

//@ cs_hfinds: cs_streq
#ifdef CS_cs_hfinds
char cs_streq(char *a, char *b);
long cs_hfinds(int *buckets, int *hashes, int *nexts, char **keys, char *key, int h)   // a string, of hash h
{
    int i = buckets[h & (((unsigned *)buckets)[-1] - 1)] - 1;
    while (i >= 0) {
        if (hashes[i] == h && cs_streq(keys[i], key))
            return i;
        i = nexts[i];
    }
    return -1;
}
#endif

//@ cs_hlink:
#ifdef CS_cs_hlink
void cs_hlink(int *buckets, int *hashes, int *nexts, int i, int h)      // entry i, of hash h, into its chain
{
    int *b = buckets + (h & (((unsigned *)buckets)[-1] - 1));
    hashes[i] = h;
    nexts[i] = *b - 1;
    *b = i + 1;
}
#endif

//@ cs_hrehash:
#ifdef CS_cs_hrehash
void cs_hrehash(int *buckets, int *hashes, int *nexts, int count)       // entries 0 .. count - 1 into new buckets
{
    unsigned mask = ((unsigned *)buckets)[-1] - 1;
    int i, *b;
    for (i = 0; i < count; i++) {
        b = buckets + (hashes[i] & mask);
        nexts[i] = *b - 1;
        *b = i + 1;
    }
}
#endif

// OrderBy and ThenBy by keys that are numbers (prelude.cs: Enumerable.cs_then): the same merges, in C.
// p is the order so far (indexes into keys and grp), q as long; elements of different groups (grp) keep
// their order, those of the same group are merged by key, the earlier first where the keys are equal.
//@ cs_mergeq:
#ifdef CS_cs_mergeq
template <class K> void cs_mergeq(K *keys, long *grp, long *p, long *q, int n, char desc)
{
    long *p0 = p, *t;
    int width, lo, mid, hi, a, b, k, pa, pb;
    char less;
    for (width = 1; width < n; width *= 2) {
        for (lo = 0; lo < n; lo += 2 * width) {
            mid = n - lo > width ? lo + width : n;
            hi = n - mid > width ? mid + width : n;
            a = lo;
            b = mid;
            k = lo;
            while (a < mid && b < hi) {
                pa = (int)p[a];
                pb = (int)p[b];
                if (grp[pb] != grp[pa])
                    less = grp[pb] < grp[pa];
                else
                    less = desc ? keys[pa] < keys[pb] : keys[pb] < keys[pa];
                q[k++] = less ? p[b++] : p[a++];
            }
            while (a < mid)
                q[k++] = p[a++];
            while (b < hi)
                q[k++] = p[b++];
        }
        t = p;
        p = q;
        q = t;
    }
    if (p != p0)
        memcpy(p0, p, (unsigned)n << 2);
}
#endif

//@ cs_mergei: cs_mergeq
#ifdef CS_cs_mergei
void cs_mergei(long *keys, long *grp, long *p, long *q, int n, char desc) { cs_mergeq(keys, grp, p, q, n, desc); }
#endif
//@ cs_mergeu: cs_mergeq
#ifdef CS_cs_mergeu
void cs_mergeu(unsigned long *keys, long *grp, long *p, long *q, int n, char desc) { cs_mergeq(keys, grp, p, q, n, desc); }
#endif
//@ cs_merges: cs_mergeq
#ifdef CS_cs_merges
void cs_merges(int *keys, long *grp, long *p, long *q, int n, char desc) { cs_mergeq(keys, grp, p, q, n, desc); }
#endif
//@ cs_mergew: cs_mergeq
#ifdef CS_cs_mergew
void cs_mergew(unsigned *keys, long *grp, long *p, long *q, int n, char desc) { cs_mergeq(keys, grp, p, q, n, desc); }
#endif
//@ cs_mergeb: cs_mergeq
#ifdef CS_cs_mergeb
void cs_mergeb(unsigned char *keys, long *grp, long *p, long *q, int n, char desc) { cs_mergeq(keys, grp, p, q, n, desc); }
#endif

//@ cs_cast: X_CAST
#ifdef CS_cs_cast
Object *cs_cast(Object *o, int id)      // (Class)o: o, if it is one
{
    if (o && !o->cs_isa(id))
        cs_err(CS_K_CAST, "InvalidCast", "Unable to cast object to the type asked for.");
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

// ---- the system, for the classes of the prelude (File, Console, Environment ...) ------
// They reach the C library through "static extern" methods, and these few routines where a
// C# string has to be made or the answer is not a number.

//@ cs_far:
#ifdef CS_cs_far
char *cs_far(char *text)                // A string constant that stayed in the bank of the code which names it (it is
{                                       // written in the call, and every part has this function: #pragma everypart),
    unsigned n = strlen(text);          // as a string of the heap. For what is seldom needed: the message of an
    char *s = cs_newstr(n);             // exception, the name of a class. (The pointer goes to the library only.)
    memcpy(s, text, n);
    return s;
}
#endif

//@ cs_fromc:
#ifdef CS_cs_fromc
char *cs_fromc(char *text)              // a string of C (ended by a 0) as a string of C#
{
    unsigned n;
    char *s;
    if (!text)
        return 0;
    n = strlen(text);
    s = cs_newstr(n);
    memcpy(s, text, n);
    return s;
}
#endif

//@ cs_errno:
#ifdef CS_cs_errno
int cs_errno() { return errno; }
#endif

//@ cs_fread:
#ifdef CS_cs_fread
char *cs_fread(char *path)              // the whole file as a string; null (and errno) if it cannot be read
{
    struct stat st;
    int fd, n;
    unsigned got = 0;
    char *s;
    if (stat(path, &st) < 0)
        return 0;
    if ((st.st_mode & S_IFMT) == S_IFDIR) {
        errno = EISDIR;
        return 0;
    }
    fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    s = cs_newstr(st.st_size);
    while (got < st.st_size) {
        n = read(fd, s + got, st.st_size - got > 512 ? 512 : st.st_size - got);
        if (n <= 0)
            break;
        got += n;
    }
    close(fd);
    ((unsigned *)s)[-1] = got;
    s[got] = 0;
    return s;
}
#endif

//@ cs_fullpath: cs_fromc
#ifdef CS_cs_fullpath
char *cs_fullpath(char *path)           // the path from the root, as .NET names a file in its messages
{
    char buf[112];
    unsigned n;
    if (path[0] == '/')
        return path;
    getcwd(buf, 48);
    n = strlen(buf);
    if (n > 1)
        buf[n++] = '/';
    while (*path && n < 110)
        buf[n++] = *path++;
    buf[n] = 0;
    return cs_fromc(buf);
}
#endif

//@ cs_isdir:
#ifdef CS_cs_isdir
int cs_isdir(char *path)                // 1: a directory, 0: a file, -1: nothing by that name
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    return (st.st_mode & S_IFMT) == S_IFDIR;
}
#endif

//@ cs_fsize:
#ifdef CS_cs_fsize
long cs_fsize(char *path)               // the length of a file, -1 if there is none
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    return (long)st.st_size | ((long)st.st_sizehi << 16);       // (a file of the SD card may be over 64K)
}
#endif

//@ cs_chunk:
#ifdef CS_cs_chunk
long cs_chunk(int fd, char which)       // The length of the next chunk of a body, from its line ("1a;more"); which: 1 for
{                                       // the first, 2 for the others, which have the end of the line before in front.
    long n = 0;                         // 0: that was all (the lines behind the last chunk are read too); -1: no such
    char c, on = 1, digits = 0;         // line came (errno 0), or the read failed (errno says why)
    int len;
    errno = 0;
    for (;;) {
        if (read(fd, &c, 1) != 1)
            return -1;
        if (c == '\n') {
            if (--which)
                continue;
            break;
        }
        if (which == 2 || c == '\r' || c == ' ')
            continue;
        if (c == ';')
            on = 0;
        if (!on)
            continue;
        if (c > '9')
            c = (c | 32) - 'a' + 10;
        else
            c -= '0';
        if (c > 15)
            return -1;
        n = (n << 4) + c;
        digits = 1;
    }
    if (!digits)
        return -1;
    if (!n)
        for (len = 0;;) {               // up to an empty line
            if (read(fd, &c, 1) != 1)
                return -1;
            if (c == '\n') {
                if (!len)
                    break;
                len = 0;
            } else if (c != '\r')
                len++;
        }
    return n;
}
#endif

//@ cs_fdhead:
#ifdef CS_cs_fdhead
char *cs_fdhead(int fd, char *room)     // The head of what a server answers, from a descriptor: its first line and the
{                                       // header lines up to the empty one, each ended by a \n. It is read a byte at a
    unsigned max = ((unsigned *)room)[-1];      // time, so that the body behind it stays unread. room is an array of
    unsigned n = 0, start = 0, len = 0; // characters to work in: a line that does not fit in what is left of it is
    char c, colon = 1, fits = 1;        // dropped, and so is a line without a colon (the first one needs none).
    char *s;                            // Null: nothing came (errno 0), or the read failed (errno says why).
    int got;
    errno = 0;
    for (;;) {
        got = read(fd, &c, 1);
        if (got < 0)
            return 0;
        if (got == 0 || c == '\n') {
            if (len) {
                if (!colon || !fits)
                    n = start;
                else
                    room[n++] = '\n';
            }
            if (got == 0 || !len)
                break;
            start = n;
            len = 0;
            colon = 0;
            fits = 1;
            continue;
        }
        if (c == '\r')
            continue;
        len++;
        if (c == ':')
            colon = 1;
        if (n + 1 < max)
            room[n++] = c;
        else
            fits = 0;
    }
    if (!n)
        return 0;
    s = cs_newstr(n);
    memcpy(s, room, n);
    return s;
}
#endif

//@ cs_utf8:
#ifdef CS_cs_utf8
char *cs_utf8(char *a)                  // The bytes of an array as text, read as UTF-8. A character here is a byte:
{                                       // what is above 127 and fits one (U+0080 to U+00FF, two bytes of UTF-8)
    unsigned n = ((unsigned *)a)[-1], i, m = 0; // becomes it, anything beyond that a ?.
    unsigned char c;
    char *s, *p;
    for (i = 0; i < n; i++)             // (a byte that continues a character adds nothing to the length)
        if (((unsigned char)a[i] & 0xC0) != 0x80)
            m++;
    if (!m)
        return (char *)cs_empty_ + 2;
    s = cs_newstr(m);
    p = s;
    for (i = 0; i < n; i++) {
        c = a[i];
        if (c < 0x80)
            *p++ = c;
        else if ((c & 0xC0) != 0x80) {
            if ((c == 0xC2 || c == 0xC3) && i + 1 < n)
                *p++ = ((c & 3) << 6) | (a[i + 1] & 0x3F);
            else
                *p++ = '?';
        }
    }
    return s;
}
#endif

//@ cs_readat:
#ifdef CS_cs_readat
int cs_readat(int fd, char *buffer, unsigned at, unsigned count)        // read into an array from element `at` on
{
    return read(fd, buffer + at, count);
}
#endif

//@ cs_writeat:
#ifdef CS_cs_writeat
int cs_writeat(int fd, char *buffer, unsigned at, unsigned count)       // write an array from element `at` on
{
    return write(fd, buffer + at, count);
}
#endif

//@ cs_readdir: cs_fromc
#ifdef CS_cs_readdir
char *cs_readdir(int fd)                // the next name of a directory that opendir opened; null at its end
{
    char name[40];
    if (readdir(fd, name) <= 0)
        return 0;
    return cs_fromc(name);
}
#endif

//@ cs_cwd: cs_fromc
#ifdef CS_cs_cwd
char *cs_cwd()
{
    char buf[64];
    getcwd(buf, 48);
    return cs_fromc(buf);
}
#endif

//@ cs_arg0: cs_fromc
#ifdef CS_cs_arg0
char *cs_arg0() { return cs_fromc(cs_argv0); }
#endif

//@ cs_hostname: cs_fromc
#ifdef CS_cs_hostname
char *cs_hostname()                     // the name in /etc/hostname: what the prompt shows
{
    char buf[40];
    int n = 0;
    int fd = open("/etc/hostname", O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, buf, 39);
        close(fd);
    }
    if (n < 0)
        n = 0;
    buf[n] = 0;
    n = 0;
    while (buf[n] > ' ')
        n++;
    buf[n] = 0;
    return cs_fromc(n ? buf : "localhost");
}
#endif

//@ cs_ticks:
#ifdef CS_cs_ticks
long cs_ticks()                         // milliseconds since the system started, in steps of 20
{
    return jiffies() * 20;
}
#endif

//@ cs_cmdline:
#ifdef CS_cs_cmdline
char **cs_cmdline()                     // Environment.GetCommandLineArgs(): the program's name, then its arguments
{
    unsigned n = ((unsigned *)cs_args)[-1], i;
    char **a = (char **)cs_get((n + 1) * 2, CS_REFS | 8, n + 1);
    unsigned len = strlen(cs_argv0);
    a[0] = cs_newstr(len);
    memcpy(a[0], cs_argv0, len);
    for (i = 0; i < n; i++)
        a[i + 1] = cs_args[i];
    return a;
}
#endif

//@ cs_readkey:
#ifdef CS_cs_readkey
int cs_key = -1;                        // a key that was looked at and not taken yet

// The next key as it is pressed, without Enter; -1: none. mode bit 0: wait for it, bit 1: CTRL+C is a
// key like the others (else it ends the program, as in .NET). The terminal stays as this leaves it,
// without echo and without lines, so that keys pressed while the program does something else wait
// quietly to be read; Console.ReadLine sets it back, and the shell does when the program has ended.
int cs_readkey(char mode)
{
    char c;
    int n, k = cs_key;
    int raw = mode & 2 ? 0 : 1 << TL_ISIG;
    if (k >= 0) {
        if (mode & 1)
            cs_key = -1;
        return k;
    }
    cs_rawtty = 1;
    ttymode(0, mode & 1 ? raw : raw | 1 << TL_NDELAY);
    n = read(0, &c, 1);
    k = c & 255;
    if (n > 0 && k == 27) {             // a cursor key sends ESC [ A (B, C, D): 256 + the letter
        ttymode(0, raw | 1 << TL_NDELAY);
        // (On a console the bytes behind the ESC are there at once. In a Terminal window of the
        // desktop, over telnet and over ssh another program types them a moment later: looked
        // for at once they were not there, and the key was ESC, then [ and A: plan item 194.
        // Each is waited for, two fifths of a second at most, asleep so that the other runs.)
        int i, bracket = 0, tries = ioctl(0, TIOCGTTY, 0) < 6 ? 1 : 20;     // (a console: all there, or ESC)
        for (i = 0; i < tries; i++) {
            if (read(0, &c, 1) <= 0) {
                if (tries > 1)
                    msleep(20);
                continue;
            }
            if (bracket) {
                k = 256 + (c & 255);
                break;
            }
            if (c != '[')
                break;
            bracket = 1;
            i = -1;
        }
    }
    if (n <= 0)
        return -1;
    if (!(mode & 1))
        cs_key = k;
    return k;
}
#endif

//@ cs_gotoxy:
#ifdef CS_cs_gotoxy
void cs_gotoxy(int left, int top)       // Console.SetCursorPosition: ESC [ row ; column H, and nothing for the collector
{
    char t[14];
    char *p = t + 14;
    unsigned v = left + 1;
    *--p = 'H';
    do {
        *--p = '0' + v % 10;
        v = v / 10;
    } while (v);
    *--p = ';';
    v = top + 1;
    do {
        *--p = '0' + v % 10;
        v = v / 10;
    } while (v);
    *--p = '[';
    *--p = 27;
    write(1, p, t + 14 - p);
}
#endif

//@ cs_termsize:
#ifdef CS_cs_termsize
int cs_termsize(char rows)              // the columns of the terminal the program writes to, or its rows: a window is small
{
    char info[64];
    int tty = ioctl(1, TIOCGTTY, 0);
    if (tty < 0 || sysinfo(SI_TERM, tty, info) < 0)
        return rows ? 24 : 80;
    return info[rows ? 2 : 1] & 255;
}
#endif

//@ cs_pwfield: cs_fromc
#ifdef CS_cs_pwfield
char *cs_pwfield(char field)            // a field of the user's line in /etc/passwd (0: the name, 5: the home), or null:
{                                       // name:x:1000:1000:name:/home/name:/bin/sh
    char buf[64], text[56];
    int fd = open("/etc/passwd", O_RDONLY, 0);
    int n, i, len = 0, at = 0;
    unsigned uid = getuid(), v = 0;
    char c, mine = 0, found = 0;
    if (fd < 0)
        return 0;
    while (!found && (n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n && !found; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                if (at == 2)
                    mine = v == uid;
                if (mine && at >= 2 && at >= field)
                    found = 1;          // (the name stands in front of the number: it is kept until that is known)
                else if (c == '\n') {
                    at = 0;
                    v = 0;
                    len = 0;
                    mine = 0;
                } else
                    at++;
            } else if (at == 2)
                v = v * 10 + (c - '0');
            else if (at == field && len < 55)
                text[len++] = c;
        }
    close(fd);
    if (!found)
        return 0;
    text[len] = 0;
    return cs_fromc(text);
}
#endif

//@ cs_write2:
#ifdef CS_cs_write2
void cs_write2(int fd, char *s)         // text to a file that is open
{
    if (s)
        write(fd, s, ((unsigned *)s)[-1]);
}
#endif

//@ cs_sbytes: cs_newarr
#ifdef CS_cs_sbytes
char *cs_sbytes(char *s, char most)     // the characters of a string as a new byte[], each its byte; null if one
{                                       // is above `most`
    unsigned n = ((unsigned *)s)[-1];
    char *a;
    if (memrun(s, n, 0, most) != n)
        return 0;
    a = cs_newarr(n, 0, CS_VALS);
    memcpy(a, s, n);
    return a;
}
#endif

//@ cs_bstr:
#ifdef CS_cs_bstr
char *cs_bstr(char *b, unsigned at, unsigned n, char most)      // and back: n bytes from at
{
    char *s;
    if (memrun(b + at, n, 0, most) != n || memchr(b + at, 0, n))        // (a string holds no 0)
        return 0;
    s = cs_newstr(n);
    memcpy(s, b + at, n);
    return s;
}
#endif

//@ cs_bcopy:
#ifdef CS_cs_bcopy
void cs_bcopy(char *from, unsigned at, char *to, unsigned where, unsigned n)    // bytes, already looked at
{
    memmove(to + where, from + at, n);
}
#endif

//@ cs_chbytes:
#ifdef CS_cs_chbytes
char *cs_chbytes(char *a) { return a; }  // a char[] as a byte[]: they are the same here
#endif

//@ cs_regrow: cs_newarr cs_stretch
#ifdef CS_cs_regrow
char *cs_regrow(char *a, unsigned n)    // a byte[] of n with what a has: a itself where there is room behind it
{
    unsigned w = ((unsigned *)a)[-1];
    char *b;
    if (n > w && cs_stretch(a, n - w, n))
        return a;
    b = cs_newarr(n, 0, CS_VALS);
    memcpy(b, a, w < n ? w : n);
    return b;
}
#endif

//@ cs_getn:
#ifdef CS_cs_getn
long cs_getn(char *b, unsigned at, int n)       // a number of 1, 2 or 4 bytes, the lowest first; n < 0: with its sign
{
    char *p = b + at;
    if (n == 4 || n == -4)
        return *(long *)p;
    if (n == 2)
        return (long)*(unsigned *)p;
    if (n == -2)
        return (long)*(int *)p;
    return n < 0 && *p > 127 ? (long)*p - 256 : (long)*p;
}

void cs_putn(char *b, unsigned at, long v)      // four bytes, the lowest first
{
    *(long *)(b + at) = v;
}
#endif

//@ cs_putn: cs_getn
//@ cs_newarrs: cs_newarr
#ifdef CS_cs_newarrs
char *cs_newarrs(long n, Object *zero)  // new S[n] of a struct S: every element an S of its own, all zeroes
{
    Object **a = (Object **)cs_newarr(n, 1, CS_REFS);
    unsigned i;
    for (i = 0; i < (unsigned)n; i++)
        a[i] = zero->cs_copy();
    return (char *)a;
}
#endif

//@ cs_oeq:
#ifdef CS_cs_oeq
char cs_oeq(Object *a, Object *b)       // object.Equals(a, b)
{
    return a == b || (a && b && a->Equals(b));
}
#endif

//@ cs_nv: X_INVALID
#ifdef CS_cs_nv
Object *cs_nv(Object *o)                // x.Value of an int? and its like
{
    if (!o)
        cs_err(CS_K_INVALID, "InvalidOperation", "Nullable object must have a value.");
    return o;
}
#endif

//@ cs_noarm: X_INVALID
#ifdef CS_cs_noarm
void cs_noarm()                         // a switch expression none of whose arms took the value
{
    cs_err(CS_K_INVALID, "InvalidOperation", "Non-exhaustive switch expression failed to match its input.");
}
#endif

//@ cs_sleep:
#ifdef CS_cs_sleep
void cs_sleep(long ms)                  // Thread.Sleep, Task.Delay
{
    while (ms > 30000) {
        msleep(30000);
        ms -= 30000;
    }
    if (ms > 0)
        msleep((int)ms);
}
#endif

//@ cs_throw:
#ifdef CS_cs_throw
void cs_throw(char *kind, char *message)        // throw new ...Exception in a program without a single catch
{
    cs_fatal(kind, message);
}
#endif

//@ cs_raise: cs_xnull
#ifdef CS_cs_raise
unsigned *cs_tpush(cs_Try *h)           // try begins: h is the innermost one now. -> where setjmp keeps the place
{
    h->up = cs_trys;
    cs_trys = h;
    return &h->sp;
}

void cs_raise(Object *e)                // throw e
{
    cs_Try *h = cs_trys;
    char *s;
    if (!e)
        cs_xnull();
    if (!h) {                           // nobody catches it: what .NET says then
        if (e == cs_oomexc)             // (with no memory left there is none for its text)
            cs_fatal("OutOfMemory", "Insufficient memory to continue the execution of the program.");
        cs_dying = 1;
        s = e->ToString();
        write(2, "Unhandled exception. ", 21);
        write(2, s, ((unsigned *)s)[-1]);
        write(2, "\n", 1);
        stacktrace();
        exit(1);
    }
    cs_trys = h->up;
    cs_exc = e;
    longjmp(&h->sp, 1);
}
#endif

//@ cs_tshort: cs_substr
#ifdef CS_cs_tshort
char *cs_tshort(char *full)             // Name of a type from its FullName: what follows the last dot
{
    unsigned n = ((unsigned *)full)[-1];
    unsigned i = n;
    while (i && full[i - 1] != '.')
        i--;
    return i ? cs_substr(full, (long)i, (long)(n - i)) : full;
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

//@ cs_broom: cs_drop cs_stretch
#ifdef CS_cs_broom
void cs_broom(unsigned more)            // room for more characters in the string being put together
{
    unsigned cap = cs_bb ? ((unsigned *)cs_bb)[-1] : 0;
    char *nb;
    char *old;
    if (cs_bn + more <= cap)
        return;
    cap = cap * 2;
    if (cap < cs_bn + more)
        cap = cs_bn + more;
    if (cap < 32)
        cap = 32;
    if (cs_bb && cs_stretch(cs_bb, cap - ((unsigned *)cs_bb)[-1], cap))
        return;
    nb = cs_newstr(cap);
    old = cs_bb;
    if (cs_bn)
        memcpy(nb, old, cs_bn);
    cs_bb = nb;
    cs_drop(old);                       // (nothing else refers to the room it has outgrown)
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

//@ cs_bend: cs_drop
#ifdef CS_cs_bend
char *cs_bend()                         // the string that was put together
{
    char *r;
    if (!cs_bn)
        return (char *)cs_empty_ + 2;
    r = cs_newstr(cs_bn);
    memcpy(r, cs_bb, cs_bn);
    if (((unsigned *)cs_bb)[-1] > 128) {
        cs_drop(cs_bb);                 // (a long one is not kept for the next time)
        cs_bb = 0;
    }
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
    int n;
    char *r;
    if (cs_rawtty) {                    // (Console.ReadKey left the terminal without lines)
        cs_rawtty = 0;
        ttymode(0, COOKED);
    }
    n = getline(t, 160);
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

//@ cs_strblank:
#ifdef CS_cs_strblank
char cs_strblank(char *s)               // string.IsNullOrWhiteSpace
{
    unsigned n, i;
    if (!s)
        return 1;
    n = ((unsigned *)s)[-1];
    for (i = 0; i < n; i++)
        if (s[i] != ' ' && (s[i] < 9 || s[i] > 13))
            return 0;
    return 1;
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

//@ cs_shash:
#ifdef CS_cs_shash
long cs_shash(char *s)                  // "text".GetHashCode()
{
    unsigned n = ((unsigned *)s)[-1], h = 5381;
    while (n--)
        h = h * 33 ^ (*s++ & 255);
    return (long)h;
}
#endif

//@ cs_stricmp:
#ifdef CS_cs_stricmp
long cs_stricmp(char *a, char *b)       // the codes compared, a letter and its capital taken for the same
{
    unsigned na, nb, i;
    char x, y;
    if (a == b)
        return 0;
    if (!a)
        return -1;
    if (!b)
        return 1;
    na = ((unsigned *)a)[-1];
    nb = ((unsigned *)b)[-1];
    for (i = 0; i < na && i < nb; i++) {
        x = a[i];
        y = b[i];
        if (x >= 'a' && x <= 'z')
            x -= 32;
        if (y >= 'a' && y <= 'z')
            y -= 32;
        if (x != y)
            return (long)x - (long)y;
    }
    return (long)na - (long)nb;
}
#endif

//@ cs_strcoll:
#ifdef CS_cs_strcoll
// string.Compare, CompareTo: the order .NET's invariant culture gives the characters of ASCII: punctuation,
// digits, letters; a letter and its capital are the same until all else is equal, then the small one comes
// first. The characters above 127 (the CPC's own) follow by their codes.
const char cs_collw[] =
    "\001\002\003\004\005\006\007\010\011\012\013\014\015\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037\040"
    "\050\056\062\076\110\077\075\061\063\064\072\102\053\052\060\073\111\112\113\114\115\116\117\120\121\122\055\054\103\104\105\057"
    "\071\123\124\125\126\127\130\131\132\133\134\135\136\137\140\141\142\143\144\145\146\147\150\151\152\153\154\065\074\066\101\051"
    "\100\123\124\125\126\127\130\131\132\133\134\135\136\137\140\141\142\143\144\145\146\147\150\151\152\153\154\067\106\070\107\161";

long cs_strcoll(char *a, char *b, char nocase)
{
    unsigned na, nb, i, x, y;
    if (a == b)
        return 0;
    if (!a)
        return -1;
    if (!b)
        return 1;
    na = ((unsigned *)a)[-1];
    nb = ((unsigned *)b)[-1];
    for (i = 0; i < na && i < nb; i++) {
        x = a[i] & 255;
        y = b[i] & 255;
        if (x == y)
            continue;
        x = x < 128 ? (cs_collw[x] & 255) : 256 + x;
        y = y < 128 ? (cs_collw[y] & 255) : 256 + y;
        if (x != y)
            return x < y ? -1 : 1;
    }
    if (na != nb)
        return na < nb ? -1 : 1;
    if (nocase)
        return 0;
    for (i = 0; i < na; i++)
        if (a[i] != b[i])
            return a[i] >= 'a' ? -1 : 1;
    return 0;
}
#endif

//@ cs_substr: X_ARGRANGE
#ifdef CS_cs_substr
char *cs_substr(char *s, long from, long n)     // s.Substring(from, n); n below 0: to the end
{
    unsigned len = ((unsigned *)s)[-1];
    char *r;
    if (n < 0)
        n = (long)len - from;
    if (from < 0 || n < 0 || from + n > (long)len)
        cs_err(CS_K_ARGRANGE, "ArgumentOutOfRange", "Index and length must refer to a location within the string.");
    if (!n)
        return (char *)cs_empty_ + 2;
    r = cs_newstr((unsigned)n);
    memcpy(r, s + (unsigned)from, (unsigned)n);
    return r;
}
#endif

//@ cs_indexof: X_ARGRANGE
#ifdef CS_cs_indexof
long cs_indexof(char *s, char *what, long from) // s.IndexOf(what, from): -1 when it is not there
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned n = ((unsigned *)what)[-1];
    unsigned i;
    if (from < 0 || from > (long)len)
        cs_err(CS_K_ARGRANGE, "ArgumentOutOfRange", "Index was out of range.");
    if (n > len)
        return -1;
    for (i = (unsigned)from; i + n <= len; i++)
        if (memcmp(s + i, what, n) == 0)
            return (long)i;
    return -1;
}
#endif

//@ cs_indexofc: X_ARGRANGE
#ifdef CS_cs_indexofc
long cs_indexofc(char *s, char c, long from)
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned i;
    if (from < 0 || from > (long)len)
        cs_err(CS_K_ARGRANGE, "ArgumentOutOfRange", "Index was out of range.");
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

//@ cs_pad: X_ARGRANGE
#ifdef CS_cs_pad
char *cs_pad(char *s, long width, char c, char left)    // PadLeft and PadRight
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned w;
    char *r;
    if (width < 0)
        cs_err(CS_K_ARGRANGE, "ArgumentOutOfRange", "Non-negative number required.");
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

//@ cs_replace: cs_indexof cs_broom cs_bs cs_bend cs_substr X_ARG
#ifdef CS_cs_replace
char *cs_replace(char *s, char *what, char *with)       // s.Replace(what, with)
{
    unsigned len = ((unsigned *)s)[-1];
    unsigned n = ((unsigned *)what)[-1];
    long at = 0;
    long hit;
    if (!n)
        cs_err(CS_K_ARG, "Argument", "The value cannot be an empty string.");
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

//@ cs_repeat: X_ARGRANGE
#ifdef CS_cs_repeat
char *cs_repeat(char c, long n)         // new string(c, n)
{
    char *r;
    if (n < 0)
        cs_err(CS_K_ARGRANGE, "ArgumentOutOfRange", "Count cannot be less than zero.");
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

//@ cs_toint: cs_parse X_ARGNULL X_FORMAT
#ifdef CS_cs_toint
long cs_toint(char *s)                  // int.Parse
{
    long v;
    if (!s)
        cs_err(CS_K_ARGNULL, "ArgumentNull", "Value cannot be null.");
    if (!cs_parse(s, &v))
        cs_err(CS_K_FORMAT, "Format", "The input string was not in a correct format.");
    return v;
}
#endif

// ---- List<T> ---------------------------------------------------------------------
// One class for every T: the elements are kept in an array of the right kind,
// and the program reaches them through their address.

//@ cs_List: X_ARGRANGE cs_stretch
#ifdef CS_cs_List
class cs_List : public Object {
public:
    char *items;                        // an array; its Length is the room there is
    unsigned count;
    char shift;                         // elements of 1 << shift bytes
    char kind;                          // CS_VALS or CS_REFS
    virtual void cs_scan();
#ifdef CS_TNAME
    virtual char *cs_tname();
#endif
};

void cs_List::cs_scan() { cs_ref(&items); }
#ifdef CS_TNAME
const char cs_listname_[] = "\041\000System.Collections.Generic.List`1";
char *cs_List::cs_tname() { return (char *)cs_listname_ + 2; }
#endif

void cs_argrange()
{
    cs_err(CS_K_ARGRANGE, "ArgumentOutOfRange", "Index was out of range. Must be non-negative and less than the size of the collection.");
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
    if (cap && cs_stretch(l->items, cap << l->shift, cap * 2))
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
#pragma element cs_ladd __csladd cs_ladd        // (libc.asm: where there is room, without a call of this)

char *cs_lat(cs_List *l, long i);       // list[i]: the address of element i (libc.asm: __cslat, which
#pragma element cs_lat __cslat cs_argrange      // knows where items, count and shift are in a cs_List)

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

#ifdef CS_cs_List
long cs_lfindo(cs_List *l, Object *o)   // IndexOf for objects: Equals decides
{
    unsigned i;
    Object **p = (Object **)l->items;
    for (i = 0; i < l->count; i++)
        if (p[i] == o || (o && p[i] && o->Equals(p[i])))
            return (long)i;
    return -1;
}
#endif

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

//@ cs_Sb: cs_stretch
#ifdef CS_cs_Sb
class cs_Sb : public Object {
public:
    char *text;                         // a string; its Length is the room there is
    unsigned n;
    virtual void cs_scan();
    virtual char *ToString();
#ifdef CS_TNAME
    virtual char *cs_tname();
#endif
};

void cs_Sb::cs_scan() { cs_ref(&text); }
#ifdef CS_TNAME
const char cs_sbname_[] = "\031\000System.Text.StringBuilder";
char *cs_Sb::cs_tname() { return (char *)cs_sbname_ + 2; }
#endif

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
        if (!b->text || !cs_stretch(b->text, cap - ((unsigned *)b->text)[-1], cap)) {
            t = cs_newstr(cap);
            if (b->n)
                memcpy(t, b->text, b->n);
            b->text = t;
        }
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

#include "csnum.cpp"
#include "csdec.cpp"
