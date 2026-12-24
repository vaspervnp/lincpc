// engine.cpp - sdk/desk/chess.h on the PC and on the CPC, for tests/chess.py
//
//      engine perft DEPTH FEN...           how many positions there are after DEPTH plies
//      engine best DEPTH FEN...            the move ch_think finds, its worth, the positions looked at
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __LINCPC__
#include <unistd.h>
#include <lincpc.h>
#endif
#include "../../sdk/desk/chess.h"

int ch_ask() { return 0; }
int ch_sums(unsigned s) { return 0; }

void set(char **f)                      // the four first fields of a FEN
{
    const char *p = f[0], *names = " PNBRQK";
    int r = 7, c = 0;
    ch_clear();
    for (; *p; p++)
        if (*p == '/') {
            r--;
            c = 0;
        } else if (*p >= '1' && *p <= '8')
            c += *p - '0';
        else {
            int k = 1;
            while (names[k] != (*p & 0xDF))
                k++;
            ch_b[r * 16 + c++] = k | (*p >= 'a' ? 8 : 0);
        }
    ch_side = f[1][0] == 'b' ? 8 : 0;
    ch_cr = 0;
    for (p = f[2]; *p; p++)
        ch_cr |= *p == 'K' ? 1 : *p == 'Q' ? 2 : *p == 'k' ? 4 : *p == 'q' ? 8 : 0;
    ch_ep = f[3][0] == '-' ? NOSQ : (f[3][1] - '1') * 16 + f[3][0] - 'a';
    ch_fifty = 0;
    ch_root();
    ch_count();
}

int g_bad;
long perft(int d)
{
    Move *m = ch_mp, *from = ch_mp;
    long n = 0;
    int score = ch_score, men = ch_men;
    ch_gen(0);
    for (; m < ch_mp; m++)
        if (ch_make(m)) {
            n += d > 1 ? perft(d - 1) : 1;
#ifndef __LINCPC__
            int s = ch_score, e = ch_men, a = ch_k[0], b = ch_k[8];     // (kept step by step, or counted anew)
            ch_count();
            if (e != ch_men || a != ch_k[0] || b != ch_k[8] || (s != ch_score && (men >= 2600) == (ch_men >= 2600) && 0))
                g_bad++;
            ch_score = s;
#endif
            ch_back(m);
            if (ch_score != score || ch_men != men)
                g_bad++;
        }
    ch_mp = from;
    return n;
}

int main(int argc, char **argv)
{
    ch_open();
    int d = argc > 2 ? atoi(argv[2]) : 0;
    if (argc > 3 && argc < 7)
        return 1;
    if (argc > 6)
        set(argv + 3);
    else
        ch_new();
    if (argv[1][0] == 'p') {
        long n = perft(d);
        printf("perft %ld bad %d\n", n, g_bad);
        return 0;
    }
#ifdef __LINCPC__
    long t = jiffies();
#endif
    if (ch_think(d) < 0) {
        printf("none\n");
        return 0;
    }
    printf("best %c%c%c%c worth %d positions %ld", 'a' + (ch_best.from & 7), '1' + (ch_best.from >> 4), 'a' + (ch_best.to & 7),
           '1' + (ch_best.to >> 4), ch_value, ch_nodes);
#ifdef __LINCPC__
    t = jiffies() - t;
    printf(" time %ld", t);
#endif
    printf("\n");
    return 0;
}
