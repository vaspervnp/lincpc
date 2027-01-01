// zmemory.h - a story's memory, in blocks of 256 bytes (sdk/story/story.cpp)
//
// map[b] is where block b is: the high byte of its address, which has bit 7 set (a program's memory is above #8000, and the
// blocks begin at whole pages). Less than 128: it is not there, or nobody has asked for it since the hand went by: then the
// other seven bits are its place, and it is taken back without reading it. The hand goes round the blocks for room (fault):
// one that was used since the last time loses bit 7, one that had lost it already goes.
enum { NFR = 96 };
#define NONE 0xFFFF
int g_fd = -1, g_swap = -1;             // the story's file; the file of /tmp for the blocks that it writes to (-1: they stay here)
char g_swapname[20];
char *map;                              // a byte a block of the story; at a whole page
char *g_fr;                             // the blocks' memory
int g_nf, g_hand, g_first;              // how many, the hand, and the first of them that may go
u16 f_blk[NFR];                         // which block each has
char *g_dirty;                          // written to since it was read: the page before the map
u16 g_nblk, g_ndyn;                     // the story's blocks, and those it may write to
int g_lost;                             // reads that failed
u16 *stk;                               // the machine's stack (zmachine.h), g_nstk words
int g_nstk;
char *v_io;                             // 256 bytes: one block of the story's file (zsave.h)
// The machine's registers, which zcore.asm has at its beginning
struct Zs {
    char *pc_;                          // the next byte of the program,
    u16 pcb_;                           // and its block, which never goes
    u16 *sp_, *fp_;                     // the next free word of the stack; the routine's first variable
    int n_;                             // an instruction: how many numbers it has,
    int op_;                            // its own: 0-31 with two, 128 with one, 176 with none, 224 with a list, 256 on the extended ones
    u16 a_[8];                          // and they
    char *map_;                         // (from here on for the core alone)
    u16 glob_, obj_;
    char ver_, shift_, lim_, req_;
    u16 blk_;
    u16 *stk_;
    u16 nblk_;
    char ndyn_;
};
#ifdef __LINCPC__
#define CORE 1
#include "zcore.h"
#pragma behind machine_open zcore_gap
int desk_call(int address, ...);
#define ZS ((struct Zs *)zcore_code)
#else
struct Zs g_zs;
#define ZS (&g_zs)
#endif
#define zpc ZS->pc_
#define zpcb ZS->pcb_
#define zsp ZS->sp_
#define zfp ZS->fp_
#define zn ZS->n_
#define zop ZS->op_
#define za ZS->a_
#ifndef __LINCPC__
int g_faults, g_frames = getenv("FRAMES") ? atoi(getenv("FRAMES")) : NFR;
#endif

void fatal(const char *why)             // it cannot go on
{
    if (g_over)
        return;
    wflush();
    o_text("\n[story: ");
    o_text(why);
    o_text("]\n");
    lc = 0;
    g_over = g_bad = 1;
}

char *frame(int m)                      // the place whose number, or high byte, is in the map
{
#ifdef __LINCPC__
    return (char *)((m | 128) << 8);
#else
    return g_fr + (m & 127) * 256;
#endif
}

void block_io(u16 b, char *p, int out)  // block b, from its file or to it
{
    int fd = b < g_ndyn && g_swap >= 0 ? g_swap : g_fd, n;
    if (lseekl(fd, (long)b << 8) < 0)
        g_lost = 1;
    n = out ? write(fd, p, 256) : read(fd, p, 256);
    if (n < 256) {
        if (n < 0 || out)
            g_lost = 1;
        else
            memset(p + n, 0, 256 - n);  // (the file's last block)
    }
}

char *fault(u16 b)                      // block b is not in the map as used
{
    int m, h;
    u16 old;
    char *p;
    if (b >= g_nblk) {
        fatal("an address outside the story");
        b = 0;                          // (which is always there)
    }
    m = map[b];
    if (m) {
        map[b] = m | 128;
        return frame(m);
    }
#ifndef __LINCPC__
    g_faults++;
#endif
    for (;;) {
        h = g_hand;
        if (++g_hand >= g_nf)
            g_hand = g_first;
        old = f_blk[h];
        if (old == NONE)
            break;
        if (old == zpcb)
            continue;
        m = map[old];
        if (m & 128) {
            map[old] = m & 127;
            continue;
        }
        map[old] = 0;
        if (old < g_ndyn && g_dirty[old]) {
            g_dirty[old] = 0;
            block_io(old, frame(m), 1);
        }
        break;
    }
    p = g_fr + (h << 8);
    block_io(b, p, 0);
    f_blk[h] = b;
#ifdef __LINCPC__
    map[b] = (unsigned)p >> 8;
#else
    map[b] = h | 128;
#endif
    if (g_lost)
        fatal("the story's file cannot be read");
    return p;
}

char *blk(u16 b)
{
    int m = b < g_nblk ? map[b] : 0;
    return m & 128 ? frame(m) : fault(b);
}

int low_of(u16 a) { return a & 255; }

int rb(u16 a) { return blk(a >> 8)[a & 255] & 255; }

int rw(u16 a)
{
    char *p = blk(a >> 8);
    int o = a & 255, v = (p[o] & 255) << 8;
    if (o < 255)
        return v | p[o + 1] & 255;
    return v | rb(a + 1);
}

void wb_(u16 a, int v)
{
    u16 b = a >> 8;
    if (b >= g_ndyn) {
        fatal("it writes where it may not");
        return;
    }
    blk(b)[a & 255] = v;
    g_dirty[b] = 1;
}

void ww(u16 a, int v)
{
    wb_(a, v >> 8);
    wb_(a + 1, v);
}

int nb()                                // the next byte of the program
{
    int v = *zpc++ & 255;
#ifdef __LINCPC__
    if (!((unsigned)zpc & 255))
#else
    if (!((unsigned long)zpc & 255))
#endif
        zpc = blk(++zpcb);
    return v;
}

int pc_low()                            // where in its block
{
#ifdef __LINCPC__
    return (unsigned)zpc & 255;
#else
    return (unsigned long)zpc & 255;
#endif
}

void setpc(u16 b, int off)
{
    zpcb = b;
    zpc = blk(b) + off;
}

void dynamic_load()                     // the memory it writes to, as the file has it
{
    char b[256];
    int fd = g_swap;
    for (u16 k = 0; k < g_ndyn; k++) {
        g_dirty[k] = 0;
        if (fd < 0)
            block_io(k, blk(k), 0);
        else {
            g_swap = -1;                // (read from the story ...
            block_io(k, b, 0);
            g_swap = fd;                // ... and written to the file)
            block_io(k, b, 1);
            if (map[k])                 // (a place that has it)
                memcpy(frame(map[k]), b, 256);
        }
    }
}

int memory_open()                       // from the story's first bytes: 1
{
    unsigned char h[64];
    struct stat st;
    long size;
    u16 end;
    g_fd = open(g_path, O_RDONLY, 0);
    if (g_fd < 0 || stat(g_path, &st) < 0 || read(g_fd, (char *)h, 64) < 64) {
        fatal(g_fd < 0 ? "no such file" : "this is no story");
        return 0;
    }
    g_ver = h[0];
    if (g_ver < 3 || g_ver > 8 || g_ver == 6) {
        fatal(g_ver > 8 || !g_ver ? "this is no story" : "a story of version 1, 2 or 6: not played here");
        return 0;
    }
#ifdef __LINCPC__
    size = (long)st.st_sizehi << 16 | st.st_size;
#else
    size = (long)st.st_sizehi << 16 | st.st_size;
#endif
    g_nblk = (size + 255) >> 8;
    end = h[14] << 8 | h[15];           // (where its static memory begins)
    g_ndyn = (end >> 8) + ((end & 255) != 0);
    if (end < 64 || g_ndyn > g_nblk) {
        fatal("this is no story");
        return 0;
    }
    g_ubrows = g_ver == 3 ? 4 : rows;   // (version 3 has the status line, and hardly ever a window under it)
    if (g_ubrows > MAXR)
        g_ubrows = MAXR;
    g_nstk = g_ver == 3 ? 700 : 1100;
    ub = plain ? 0 : malloc(g_ubrows * cols);
    stk = (u16 *)malloc(g_nstk * 2);
    v_io = malloc(256);
#ifdef __LINCPC__
    // One piece of memory, from a whole page on: what was written to (a page), the map (any address of 16 bits has its byte
    // there, and one more), and the blocks, as many as there is room for beside 1,500 bytes for the program's own stack
    int pages = ((g_nblk < 256 ? 256 : g_nblk) + 256) >> 8;
    unsigned room = stackroom() - 1500 - 255;
    g_nf = (int)(room >> 8) - pages - 1;
    char *m = room < 40000 && g_nf > 26 ? malloc(((g_nf + pages + 1) << 8) + 255) : 0;
    if (!m || !stk || !v_io) {
        fatal("no memory");
        return 0;
    }
    if (g_nf > NFR)
        g_nf = NFR;
    g_dirty = (char *)(((unsigned)m + 255) & 0xFF00);
    map = g_dirty + 256;
    g_fr = map + (pages << 8);
    memset(g_dirty, 0, (pages + 1) << 8);
#else
    map = (char *)aligned_alloc(256, (g_nblk + 511) & ~255);
    g_dirty = (char *)calloc(256, 1);
    g_nf = g_frames;
    g_fr = (char *)aligned_alloc(256, NFR * 256);
#endif
    memset(map, 0, g_nblk);
    for (int k = 0; k < g_nf; k++)
        f_blk[k] = NONE;
    zpcb = NONE;
    if (g_ndyn <= g_nf - 24)            // all of it stays, and 24 places at least for the rest
        g_first = 0;                    // (for now: dynamic_load takes the first places in order)
    else {
        strcpy(g_swapname, "/tmp/.zm");
        itoa(getpid(), g_swapname + 8);
        g_swap = open(g_swapname, O_RDWR | O_CREAT | O_TRUNC, 0600);
        if (g_swap < 0) {
            fatal("no room in /tmp");
            return 0;
        }
    }
    return 1;
}

void memory_close()
{
    if (g_swap >= 0) {
        close(g_swap);
        unlink(g_swapname);
    }
}
