// lzh.h - an .lzh file's first member as it is unpacked: methods -lh5- (a window of 8K) and -lh0- (as it is). Songs in .ym files
// come so (ymopen.cpp, plan item 238)
//
// The program gives lz_get() (the next byte of the file, -1 at the end) and lz_take(p, n) (bytes that have come out; not 0:
// enough). The tables of the two Huffman codes and the tree beside them are 6K behind the code, in
// its bank, so all of this is one part of the program; the window of 8K comes from malloc.
#ifndef PLAY_LZH_H
#define PLAY_LZH_H
#include <string.h>
#include <stdlib.h>

int lz_get();
int lz_take(const char *p, int n);

#ifdef __LINCPC__
typedef unsigned U16;
#else
typedef unsigned short U16;
#endif
enum { LZ_WIN = 8192, LZ_NC = 510, LZ_NP = 14, LZ_NT = 19, LZ_CBITS = 9, LZ_PBITS = 6 };
U16 lz_buf;                             // the bits that come next, the first is bit 15
int lz_sub, lz_nsub;                    // the byte behind them, so many of its bits are left
char *lz_win;
char lz_clen[LZ_NC + 2];                // the lengths of the codes of letters and of lengths
char lz_plen[LZ_NT + 1];
int lz_ctab[1 << LZ_CBITS], lz_left[2 * LZ_NC], lz_right[2 * LZ_NC];
int lz_ptab[1 << LZ_PBITS];
int lz_bad;

#ifdef __LINCPC__
// Most letters go through lzhcore.asm; those near the window's end, a block's or the input's buffer's are left to the C++
struct LzState {
    U16 bits;
    char sub, nsub;
    U16 block, at, stop;
    char *win, *in, *inend;
    int *ctab, *left, *right;
    char *clen;
    int *ptab;
    char *plen;
    int bad;
};
struct LzState lz_s;
int lz_core;
#pragma behind lz_fill lzhc_code
#pragma behind lz_fill lzhc_rel
#include "place.h"
#include "lzhcb.h"
#endif

#ifdef __LINCPC__
#pragma behind lz_fill lz_ctab
#pragma behind lz_fill lz_left
#pragma behind lz_fill lz_right
#pragma behind lz_fill lz_clen
#pragma part lz_fill
#endif
void lz_fill(int n)                     // n bits are done with
{
    while (n > lz_nsub) {
        n -= lz_nsub;
        lz_buf = lz_buf << lz_nsub | (U16)(lz_sub & 255) >> (8 - lz_nsub);
        lz_sub = lz_get();
        if (lz_sub < 0) {
            lz_sub = 0;
            if (++lz_bad > 40)          // (some are read ahead)
                lz_bad = 1000;
        }
        lz_nsub = 8;
    }
    lz_buf = lz_buf << n | (U16)(lz_sub & 255) >> (8 - n);
    lz_sub = lz_sub << n;
    lz_nsub -= n;
}

unsigned lz_bits(int n)
{
    unsigned v;
    if (!n)
        return 0;
    v = lz_buf >> (16 - n);
    lz_fill(n);
    return v;
}

// A table for the first `bits` bits of a code of n letters, and a tree for what is longer: from their lengths
void lz_table(int n, const char *len, int bits, int *tab)
{
    U16 count[17], start[18], size, next, k;
    int i, ch, l, avail = n, *p;
    for (i = 0; i < 17; i++)
        count[i] = 0;
    for (i = 0; i < n; i++)
        count[len[i] & 255]++;
    start[1] = 0;
    for (i = 1; i < 17; i++)
        start[i + 1] = start[i] + (count[i] << (16 - i));
    if (start[17])                      // (they must fill it to the brim: 65536)
        lz_bad = 1000;
    memset((char *)tab, 0, (1 << bits) * sizeof(int));
    for (ch = 0; ch < n; ch++) {
        l = len[ch];
        if (!l)
            continue;
        k = start[l];
        size = 1 << (16 - l);
        next = k + size;
        start[l] = next;
        if (l <= bits) {
            unsigned a = k >> (16 - bits), b = l == bits ? a + 1 : a + (1 << (bits - l));
            for (; a < b && a < (unsigned)1 << bits; a++)
                tab[a] = ch;
        } else {
            p = &tab[k >> (16 - bits)];
            k = k << bits;
            for (i = l - bits; i; i--) {
                if (!*p) {
                    if (avail >= 2 * LZ_NC) {
                        lz_bad = 1000;
                        return;
                    }
                    lz_left[avail] = lz_right[avail] = 0;
                    *p = avail++;
                } else if (*p < n) {    // (a letter is here already: too many codes)
                    lz_bad = 1000;
                    return;
                }
                p = k & 0x8000 ? &lz_right[*p] : &lz_left[*p];
                k = k << 1;
            }
            *p = ch;
        }
    }
}

int lz_letter(int n, const int *tab, int bits, const char *len)         // the next letter of a code
{
    int j = tab[lz_buf >> (16 - bits)];
    if (j >= n) {
        U16 mask = 0x8000 >> bits;
        do {
            j = lz_buf & mask ? lz_right[j] : lz_left[j];
            mask = mask >> 1;
        } while (j >= n && mask);
        if (j >= n) {
            lz_bad = 1000;
            j = 0;
        }
    }
    lz_fill(len[j]);
    return j;
}

void lz_lengths(int n, int bits, int special)   // the lengths of the small codes
{
    int i = 0, c, k = lz_bits(bits);
    U16 mask;
    if (!k) {
        c = lz_bits(bits);
        memset(lz_plen, 0, n);
        for (i = 0; i < 1 << LZ_PBITS; i++)
            lz_ptab[i] = c;
        return;
    }
    while (i < k && i < n) {
        c = lz_buf >> 13;
        if (c == 7)
            for (mask = 0x1000; mask & lz_buf && c < 16; mask = mask >> 1)
                c++;
        lz_fill(c < 7 ? 3 : c - 3);
        lz_plen[i++] = c;
        if (i == special)
            for (c = lz_bits(2); c && i < n; c--)
                lz_plen[i++] = 0;
    }
    while (i < n)
        lz_plen[i++] = 0;
    lz_table(n, lz_plen, LZ_PBITS, lz_ptab);
}

void lz_letters()                       // and of the large one
{
    int i = 0, c, n = lz_bits(9);
    if (!n) {
        c = lz_bits(9);
        memset(lz_clen, 0, LZ_NC);
        for (i = 0; i < 1 << LZ_CBITS; i++)
            lz_ctab[i] = c;
        return;
    }
    while (i < n && i < LZ_NC && lz_bad < 1000) {
        c = lz_letter(LZ_NT, lz_ptab, LZ_PBITS, lz_plen);
        if (c <= 2) {
            c = !c ? 1 : c == 1 ? lz_bits(4) + 3 : lz_bits(9) + 20;
            while (c-- && i < LZ_NC)
                lz_clen[i++] = 0;
        } else
            lz_clen[i++] = c - 2;
    }
    while (i < LZ_NC)
        lz_clen[i++] = 0;
    lz_table(LZ_NC, lz_clen, LZ_CBITS, lz_ctab);
}

// The member's `size` bytes: 0, or -1 when it is damaged (or there is no room)
int lz_unpack(long size)
{
    unsigned block = 0;
    int at = 0, sent = 0, c, n, from;
    lz_win = (char *)malloc(LZ_WIN);
    if (!lz_win)
        return -1;
    memset(lz_win, ' ', LZ_WIN);
#ifdef __LINCPC__
    lz_s.win = lz_win;
    lz_s.ctab = lz_ctab;
    lz_s.left = lz_left;
    lz_s.right = lz_right;
    lz_s.clen = lz_clen;
    lz_s.ptab = lz_ptab;
    lz_s.plen = lz_plen;
    lz_core = placed((char *)lzhc_code, lzhc_rel, lzhc_nrel);
#endif
    lz_buf = 0;
    lz_sub = lz_nsub = lz_bad = 0;
    lz_fill(16);
    while (size > 0 && lz_bad < 1000) {
        if (!block) {
            block = lz_bits(16);
            lz_lengths(LZ_NT, 5, 3);
            lz_letters();
            lz_lengths(LZ_NP, 4, -1);
            if (lz_bad >= 1000)
                break;
        }
#ifdef __LINCPC__
        from = LZ_WIN - 256;
        if (from > sent + 1024)
            from = sent + 1024;
        if (size > 1300 && at < from && g_n - g_at > 8) {
            lz_s.bits = lz_buf;
            lz_s.sub = lz_sub;
            lz_s.nsub = lz_nsub;
            lz_s.block = block;
            lz_s.at = at;
            lz_s.stop = from;
            lz_s.in = g_buf + g_at;
            lz_s.inend = g_buf + g_n - 8;
            desk_call(lz_core, (int)&lz_s, 0, 0, 0);
            lz_buf = lz_s.bits;
            lz_sub = lz_s.sub & 255;
            lz_nsub = lz_s.nsub;
            block = lz_s.block;
            size -= lz_s.at - at;
            at = lz_s.at;
            g_at = lz_s.in - g_buf;
            if (at - sent >= 1024) {
                if (lz_take(lz_win + sent, at - sent))
                    return 0;
                sent = at;
            }
            continue;
        }
#endif
        block--;
        c = lz_letter(LZ_NC, lz_ctab, LZ_CBITS, lz_clen);
        if (c < 256) {
            lz_win[at++] = c;
            size--;
        } else {
            n = c - 253;                // so many bytes of those before
            c = lz_letter(LZ_NP, lz_ptab, LZ_PBITS, lz_plen);
            if (c > 1)
                c = (1 << (c - 1)) + lz_bits(c - 1);
            if (n > size)
                n = size;
            size -= n;
            from = (at - c - 1) & (LZ_WIN - 1);
            if (at + n < LZ_WIN && from + n < LZ_WIN) {
                char *t = lz_win + at;
                if (!c)
                    memset(t, t[-1], n);
                else if (c >= n)
                    memmove(t, lz_win + from, n);
                else
                    for (int i = 0; i < n; i++)
                        t[i] = lz_win[from + i];
                at += n;
            } else
                while (n--) {
                    lz_win[at++] = lz_win[from++ & (LZ_WIN - 1)];
                    if (at == LZ_WIN) {
                        if (lz_take(lz_win + sent, LZ_WIN - sent))
                            return 0;
                        at = sent = 0;
                    }
                }
        }
        if (at == LZ_WIN || at - sent >= 1024) {
            if (lz_take(lz_win + sent, at - sent))
                return 0;
            sent = at &= LZ_WIN - 1;
        }
    }
    if (at > sent)
        lz_take(lz_win + sent, at - sent);
    return size > 0 || lz_bad >= 1000 ? -1 : 0;
}
#endif
